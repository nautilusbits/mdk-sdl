#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "engine/diagnostics/Zones.h"
#include "engine/render/DebugPanel.h"
#include "game/dev_tools/DevConsole.h"
#include "game/dev_tools/EnemyTags.h"
#include "game/dev_tools/ICommandTarget.h"

namespace Mdk::Engine::Platform
{
    class Input;
}

namespace Mdk::Engine::Render
{
    class Renderer;
}

namespace Mdk::Game::Hud
{
    class FontView;
}

namespace Mdk::Game::DevTools
{
    class ConsoleView;
    class DevSession;
    class DevTextView;

    // The developer tools of every screen: the console (Grave), the FPS line (F3) and the debug
    // overlay (the console's debug).
    // The game updates them before each screen's frame; while the console is open the screen runs
    // on without input.
    //   Input ──► Grave, F3 ──► console / FPS line
    //         └─► console open? ──► console's line, the screen gets nothing : the screen's keys
    class DevUi
    {
    public:
        DevUi(std::shared_ptr<DevConsole> console, std::function<void()> toggleFps)
            : _console(std::move(console)), _toggleFps(std::move(toggleFps)) {}

        DevConsole& Console() const { return *_console; }

        // The frame's keys: returns ConsoleState.Open when the console had them (also on the frame
        // Grave opens it, so its character isn't typed elsewhere).
        ConsoleState Update(Engine::Platform::Input& input, float elapsed);

        // The tests' --console: the console opens and runs these lines, once.
        void RunOnce(const std::optional<std::string>& lines);

    private:
        std::shared_ptr<DevConsole> _console;
        std::function<void()> _toggleFps;
        bool _optionRan = false;
    };

    // Draws the developer tools on the canvas over any screen: the FPS line, or the
    // debug overlay in its place (the frame's timings, then the screen's lines), and the console.
    class DevUiView
    {
    public:
        DevUiView(Engine::Render::Renderer& renderer, std::shared_ptr<Hud::FontView> font);
        ~DevUiView();

        ConsoleView& Console() const { return *_console; }

        // The GPU's and the display's lines, set when they change.
        std::vector<std::string> System;

        // The screen under the tools: asked only for what is shown.
        struct ScreenSource
        {
            std::function<std::vector<std::string>()> Lines;
            std::function<std::vector<EnemyTag>()> Enemies;
        };

        void Draw(DevUi& dev, DevSession& session, const ScreenSource& screen);

    private:
        // The overlay's text is made again this often (seconds): its numbers are averages, and
        // making it every frame would make garbage every frame.
        static constexpr double Refresh = 0.25;
        // With the enemies marked the table is smaller, off the view's centre.
        static constexpr float WorldShare = 0.45f;

        Engine::Render::Renderer& _renderer;
        // ConsoleView draws through it (C#: captured by its constructor).
        std::shared_ptr<DevTextView> _text;
        std::shared_ptr<ConsoleView> _console;
        // The table or the FPS line, with the graphs and labels.
        Engine::Render::DebugPanel _panel;
        Engine::Diagnostics::Zones _zones;
        // What the texts were last made for, and when.
        DebugLevel _shown = DebugLevel::Off;
        long long _made = 0;

        // Whether the texts are due again.
        bool Due(DebugLevel level);

        void MakeLines(DebugLevel level, DevSession& session, const ScreenSource& screen);
        void MarkEnemies(const std::vector<EnemyTag>& enemies);
    };
}
