#pragma once

#include <memory>
#include <optional>

#include "engine/diagnostics/LogRing.h"
#include "engine/diagnostics/LogWriter.h"
#include "engine/diagnostics/Profiler.h"
#include "game/dev_tools/CommandHistory.h"
#include "game/dev_tools/ICommandTarget.h"

namespace Mdk::Game::DevTools
{
    // What the developer tools keep for the whole session: the log the console shows (the
    // program's output), the frame timings, the console's history, whether the FPS line and the
    // debug overlay are shown, and god mode, noclip and onehit (every level's Kurt gets them).
    class DevSession
    {
    public:
        Engine::Diagnostics::LogRing& Log = Engine::Diagnostics::Log::Capture(Engine::Diagnostics::Log::Lines);
        Engine::Diagnostics::Profiler Profiler;
        std::shared_ptr<CommandHistory> History = std::make_shared<CommandHistory>();
        Switch Fps = Switch::Off;
        DebugLevel Debug = DebugLevel::Off;
        Switch God = Switch::Off;
        Switch Noclip = Switch::Off;
        Switch OneHit = Switch::Off;

        // Without a value: the other one.
        Switch SetFps(std::optional<Switch> value = std::nullopt)
        {
            return Fps = value.value_or(Fps == Switch::On ? Switch::Off : Switch::On);
        }

        // Without a level: off, or the last one shown.
        DebugLevel SetDebug(std::optional<DebugLevel> level)
        {
            Debug = level.value_or(Debug == DebugLevel::Off ? _lastDebug : DebugLevel::Off);
            if (Debug != DebugLevel::Off)
            {
                _lastDebug = Debug;
            }

            return Debug;
        }

        // A menu asked for the console (phones have no Grave key); the game opens it next frame.
        bool ConsoleAsked = false;

    private:
        DebugLevel _lastDebug = DebugLevel::Text;
    };
}
