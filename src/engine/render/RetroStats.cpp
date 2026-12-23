#include "engine/render/RetroStats.h"

namespace Mdk::Engine::Render
{
    namespace Retro = retroeng::render;

    RetroStats::RetroStats(Retro::Renderer& engine) : _engine(engine), _view(engine)
    {
        _frame.table_corner = retroeng::devtools::OverlayCorner::BottomLeft;
        _frame.graph_corner = retroeng::devtools::OverlayCorner::TopRight;
        _engine.ui = [this](Retro::Resolution window)
        {
            if (_shown)
            {
                Draw(window);
            }
        };
    }

    void RetroStats::Show(float top)
    {
        _shown = true;
        _top = top;
    }

    void RetroStats::EndFrame()
    {
        if (!_shown)
        {
            Restart();
            return;
        }

        _shown = false;
        _presented++;
        const auto now = Clock::now();
        _stats.pump(now, _presented, _engine);
        _stats.fill_graphs(_frame);
        if (now - _made < Refresh)
        {
            return;
        }

        _made = now;
        _frame.clear();
        _stats.fill_rows(_frame);
    }

    void RetroStats::Restart()
    {
        if (_presented == 0)
        {
            return;
        }

        _stats = Retro::StatsBlock();
        _frame.clear();
        _frame.graphs.clear();
        _made = {};
        _presented = 0;
    }

    void RetroStats::Draw(Retro::Resolution window)
    {
        _frame.margins.top = _top * static_cast<float>(window.height);
        _frame.scale = Fit(window);
        _view.draw(_engine, _frame, window);
    }

    int RetroStats::Fit(Retro::Resolution window)
    {
        for (int scale = MaxScale; scale > 1; scale--)
        {
            _frame.scale = scale;
            const auto sizes = Retro::DebugOverlayView::measure(_frame);
            const auto wide = sizes.table.width + sizes.graphs.width;
            const auto high = sizes.graphs.height + static_cast<int>(_frame.margins.top);
            if (wide <= window.width && high <= window.height)
            {
                return scale;
            }
        }

        return 1;
    }
}
