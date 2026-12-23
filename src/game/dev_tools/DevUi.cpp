#include "game/dev_tools/DevUi.h"

#include "core/DotNet.h"
#include "engine/platform/Input.h"
#include "engine/render/Renderer.h"
#include "game/dev_tools/ConsoleView.h"
#include "game/dev_tools/DevSession.h"
#include "game/dev_tools/DevTextView.h"
#include "game/dev_tools/OverlayText.h"
#include "game/hud/FontView.h"

namespace Mdk::Game::DevTools
{
    using Engine::Platform::RawKey;
    using Engine::Render::DebugGraphs;
    using Engine::Render::DebugSide;

    ConsoleState DevUi::Update(Engine::Platform::Input& input, float elapsed)
    {
        if (input.WasPressed(RawKey::F3))
        {
            _toggleFps();
        }

        auto grave = input.WasPressed(RawKey::Grave);
        if (_console->Update(input, elapsed) == ConsoleState::Closed && !grave)
        {
            return ConsoleState::Closed;
        }

        input.Withhold();
        return ConsoleState::Open;
    }

    void DevUi::RunOnce(const std::optional<std::string>& lines)
    {
        if (!lines || _optionRan)
        {
            return;
        }

        _optionRan = true;
        _console->Toggle();
        _console->Run(*lines);
    }

    DevUiView::DevUiView(Engine::Render::Renderer& renderer, std::shared_ptr<Hud::FontView> font)
        : _renderer(renderer)
    {
        _text = std::make_shared<DevTextView>(renderer, std::move(font));
        _console = std::make_shared<ConsoleView>(*_text);
    }

    DevUiView::~DevUiView() = default;

    void DevUiView::Draw(DevUi& dev, DevSession& session, const ScreenSource& screen)
    {
        const auto level = session.Debug;
        _zones.Set(level != DebugLevel::Off ? Engine::Diagnostics::ZoneTiming::On : Engine::Diagnostics::ZoneTiming::Off);
        if (level != DebugLevel::Off || session.Fps == Switch::On)
        {
            if (Due(level) || _panel.Lines.empty())
            {
                MakeLines(level, session, screen);
            }

            _panel.Top = ConsoleView::Bottom(dev.Console());
            _panel.Side = level != DebugLevel::Off ? DebugSide::Left : DebugSide::Right;
            _panel.Graphs = level >= DebugLevel::Graphs ? DebugGraphs::On : DebugGraphs::Off;
            _panel.Share = level >= DebugLevel::World ? WorldShare : 1.f;
            MarkEnemies(level >= DebugLevel::World ? screen.Enemies() : std::vector<EnemyTag>());
            _renderer.ShowDebug(_panel);
        }

        _console->Draw(dev.Console(), session.Log);
    }

    void DevUiView::MakeLines(DebugLevel level, DevSession& session, const ScreenSource& screen)
    {
        const auto frames = session.Profiler.LastSecond();
        const auto figures = _renderer.Figures();
        if (level == DebugLevel::Off)
        {
            _panel.Lines = {{OverlayText::Fps(frames, _renderer.Stats(), figures.Bytes())}};
            return;
        }

        _panel.Lines = OverlayText::Lines({frames, _zones.Times(), _renderer.Stats(), figures, MemorySample::Now(), screen.Lines(), System});
    }

    void DevUiView::MarkEnemies(const std::vector<EnemyTag>& enemies)
    {
        EnemyTags::DrawLines(_renderer, enemies);
        _panel.Tags.clear();
        for (const auto& enemy : enemies)
        {
            _panel.Tags.push_back(enemy.Label);
        }
    }

    bool DevUiView::Due(DebugLevel level)
    {
        auto seconds = static_cast<double>(StopwatchTicks() - _made) / StopwatchFrequency;
        if (level == _shown && seconds < Refresh)
        {
            return false;
        }

        _shown = level;
        _made = StopwatchTicks();
        return true;
    }
}
