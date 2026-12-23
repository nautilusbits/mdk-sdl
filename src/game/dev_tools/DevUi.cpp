#include "game/dev_tools/DevUi.h"

#include "core/DotNet.h"
#include "engine/platform/Input.h"
#include "engine/render/Renderer.h"
#include "game/dev_tools/ConsoleView.h"
#include "game/dev_tools/DevSession.h"
#include "game/dev_tools/DevTextView.h"
#include "game/dev_tools/OverlayText.h"
#include "game/dev_tools/OverlayView.h"
#include "game/hud/FontView.h"

namespace Mdk::Game::DevTools
{
    using Engine::Platform::RawKey;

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
        _overlay = std::make_shared<OverlayView>(*_text);
        _console = std::make_shared<ConsoleView>(*_text);
    }

    DevUiView::~DevUiView() = default;

    void DevUiView::Draw(DevUi& dev, DevSession& session, const std::function<std::vector<std::string>()>& screen)
    {
        auto top = ConsoleView::Bottom(dev.Console());
        if (session.Debug != DebugLevel::Off)
        {
            if (Due(session.Debug))
            {
                OverlaySample sample{&session.Profiler, _renderer.Stats(), MemorySample::Now(), screen()};
                sample.System = System;
                _lines = OverlayText::Lines(sample);
            }

            _overlay->Draw(_lines, top);
        }
        else if (session.Fps == Switch::On)
        {
            if (Due(session.Debug) || _fps.empty())
            {
                _fps = OverlayText::Fps(session.Profiler.LastSecond(), _renderer.Stats().DrawCalls);
            }

            _overlay->DrawRight(_fps, top);
        }

        if (session.Debug == DebugLevel::Graphs)
        {
            _renderer.DrawStats(top);
        }

        _console->Draw(dev.Console(), session.Log);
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
