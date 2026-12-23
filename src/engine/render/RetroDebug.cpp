#include "engine/render/RetroDebug.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Mdk::Engine::Render
{
    namespace Retro = retroeng::render;
    namespace Tools = retroeng::devtools;

    namespace
    {
        // The places a tag tries, in its heights from its own: up first.
        constexpr std::array<float, 9> TagSteps{0.0f, -1.1f, 1.1f, -2.2f, 2.2f, -3.3f, 3.3f, -4.4f, 4.4f};

        retroeng::Vec4 ColourOf(DebugTone tone)
        {
            switch (tone)
            {
                case DebugTone::Dim:
                    return {0.55f, 0.66f, 0.58f, 1.0f};
                case DebugTone::Mark:
                    return {1.0f, 0.82f, 0.2f, 1.0f};
                default:
                    return {0.80f, 0.92f, 0.82f, 1.0f};
            }
        }

        // The lines as a table of one column: the first as its heading, the rest its rows.
        void Fill(Tools::OverlayTable& table, const std::vector<DebugLine>& lines)
        {
            table.columns.clear();
            table.cells.clear();
            if (lines.empty())
            {
                return;
            }

            size_t widest = 0;
            for (const auto& line : lines)
            {
                widest = std::max(widest, line.Text.size());
            }

            table.columns.push_back({lines.front().Text, static_cast<int>(widest)});
            for (size_t i = 1; i < lines.size(); i++)
            {
                Tools::TableCell cell;
                cell.text = lines[i].Text;
                cell.colour = ColourOf(lines[i].Tone);
                table.cells.push_back(std::move(cell));
            }
        }

        bool Overlap(const Retro::Rect& a, const Retro::Rect& b)
        {
            return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
        }
    }

    RetroDebug::RetroDebug(Retro::Renderer& engine) : _engine(engine), _view(engine), _drawn(Retro::MeshHandle{}, 1.0f)
    {
        _engine.ui = [this](Retro::Resolution window)
        {
            if (_panel != nullptr)
            {
                Draw(window);
            }
        };
    }

    void RetroDebug::Show(const DebugPanel& panel, const Tools::OverlayMargins& margins)
    {
        _panel = &panel;
        _margins = margins;
    }

    void RetroDebug::EndFrame()
    {
        const auto graphs = _panel != nullptr && _panel->Graphs == DebugGraphs::On;
        _panel = nullptr;
        if (!graphs)
        {
            Restart();
            return;
        }

        _presented++;
        _stats.pump(Clock::now(), _presented, _engine);
    }

    void RetroDebug::Restart()
    {
        if (_presented == 0)
        {
            return;
        }

        _stats = Retro::StatsBlock();
        _presented = 0;
    }

    void RetroDebug::Draw(Retro::Resolution window)
    {
        Fill(_frame.table, _panel->Lines);
        _frame.graphs.clear();
        if (_panel->Graphs == DebugGraphs::On)
        {
            _stats.fill_graphs(_frame);
        }

        Layout(window);
        _drawn.clear();
        _view.draw(_drawn, _frame, _canvas);
        for (const auto& tag : _panel->Tags)
        {
            DrawTag(tag);
        }

        Submit();
    }

    void RetroDebug::Submit()
    {
        _vertices = _drawn.ui_vertices();
        for (auto& vertex : _vertices)
        {
            vertex.position.x *= _shrink;
            vertex.position.y *= _shrink;
        }

        _draws = _drawn.ui_draws();
        for (auto& draw : _draws)
        {
            const auto left = static_cast<int>(std::floor(static_cast<float>(draw.clip.x) * _shrink));
            const auto top = static_cast<int>(std::floor(static_cast<float>(draw.clip.y) * _shrink));
            const auto right = static_cast<int>(std::ceil(static_cast<float>(draw.clip.right()) * _shrink));
            const auto bottom = static_cast<int>(std::ceil(static_cast<float>(draw.clip.bottom()) * _shrink));
            draw.clip = {left, top, right - left, bottom - top};
        }

        const auto& indices = _drawn.ui_indices();
        _engine.draw_ui(_vertices.data(), _vertices.size(), indices.data(), indices.size(), _draws.data(), _draws.size());
    }

    void RetroDebug::Resize(float size, Retro::Resolution window)
    {
        _frame.scale = static_cast<int>(std::ceil(size));
        _shrink = size / static_cast<float>(_frame.scale);
        _canvas.width = static_cast<int>(static_cast<float>(window.width) / _shrink);
        _canvas.height = static_cast<int>(static_cast<float>(window.height) / _shrink);

        const auto height = static_cast<float>(_canvas.height);
        _frame.margins = {_margins.left * height, _margins.top * height, _margins.right * height, _margins.bottom * height};
    }

    void RetroDebug::Layout(Retro::Resolution window)
    {
        _frame.graph_corner = Tools::OverlayCorner::TopRight;
        _taken.clear();
        if (_panel->Side == DebugSide::Right)
        {
            _frame.table_corner = Tools::OverlayCorner::TopRight;
            auto scale = std::clamp((window.height + LinePixels / 2) / LinePixels, 1, MaxScale);
            Resize(static_cast<float>(scale), window);
            while (scale > 1 && Retro::DebugOverlayView::measure(_frame).table.width > _canvas.width)
            {
                scale--;
                Resize(static_cast<float>(scale), window);
            }

            return;
        }

        _frame.table_corner = Tools::OverlayCorner::TopLeft;
        auto size = std::clamp(static_cast<float>(window.height) / TextPixels, 1.0f, static_cast<float>(MaxScale));
        Resize(size, window);
        while (size > 1.0f && !Fits())
        {
            size = std::max(size - SizeStep, 1.0f);
            Resize(size, window);
        }

        const auto fits = Fits();
        auto sizes = Retro::DebugOverlayView::measure(_frame);
        const auto left = static_cast<int>(_frame.margins.left);
        const auto top = static_cast<int>(_frame.margins.top);
        const auto right = _canvas.width - static_cast<int>(_frame.margins.right);
        const auto bottom = _canvas.height - static_cast<int>(_frame.margins.bottom);
        if (!fits)
        {
            // A narrow window: the graphs go under the table, or away.
            _frame.graph_corner = Tools::OverlayCorner::BottomLeft;
            if (top + sizes.table.height + sizes.graphs.height > bottom)
            {
                _frame.graphs.clear();
                sizes.graphs = {};
            }
        }

        _taken.push_back({left, top, sizes.table.width, sizes.table.height});
        _taken.push_back(fits ? Retro::Rect{right - sizes.graphs.width, top, sizes.graphs.width, sizes.graphs.height}
                              : Retro::Rect{left, bottom - sizes.graphs.height, sizes.graphs.width, sizes.graphs.height});
    }

    bool RetroDebug::Fits() const
    {
        const auto wide = _canvas.width - static_cast<int>(_frame.margins.left + _frame.margins.right);
        const auto high = _canvas.height - static_cast<int>(_frame.margins.top + _frame.margins.bottom);
        const auto sizes = Retro::DebugOverlayView::measure(_frame);
        return sizes.table.width + sizes.graphs.width <= wide && std::max(sizes.table.height, sizes.graphs.height) <= high;
    }

    void RetroDebug::DrawTag(const DebugTag& tag)
    {
        if (!_camera.has_value())
        {
            return;
        }

        const retroeng::Vec2 size{static_cast<float>(_canvas.width), static_cast<float>(_canvas.height)};
        const auto at = Tools::project_to_window(*_camera, {tag.At.X, tag.At.Y, tag.At.Z}, size);
        // Asked this way round, NaN (a broken save) is out too.
        if (!at.has_value() || !(at->x >= 0.0f && at->x <= size.x && at->y >= 0.0f && at->y <= size.y))
        {
            return;
        }

        Fill(_tag.table, tag.Lines);
        _tag.scale = _frame.scale;
        const auto box = Retro::DebugOverlayView::measure(_tag).table;
        const auto x = std::clamp(static_cast<int>(at->x) - box.width / 2, 0, std::max(_canvas.width - box.width, 0));
        for (const float step : TagSteps)
        {
            const auto y = static_cast<int>(at->y + (step - 1.0f) * static_cast<float>(box.height));
            const Retro::Rect place{x, y, box.width, box.height};
            if (!IsFree(place))
            {
                continue;
            }

            _taken.push_back(place);
            _tag.margins = {static_cast<float>(x), static_cast<float>(y), 0.0f, 0.0f};
            _view.draw(_drawn, _tag, _canvas);
            return;
        }
    }

    bool RetroDebug::IsFree(const Retro::Rect& box) const
    {
        return box.y >= static_cast<int>(_frame.margins.top) && box.bottom() <= _canvas.height
            && std::none_of(_taken.begin(), _taken.end(), [&box](const auto& other) { return Overlap(box, other); });
    }
}
