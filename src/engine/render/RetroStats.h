#pragma once

#include <chrono>

#include <retroeng/core/debug_overlay.h>
#include <retroeng/render/debug_overlay_view.h>

namespace Mdk::Engine::Render
{
    // RetroEng's figures and graphs over the frame, in window pixels (its UI pass):
    //   +--------------------------------------+
    //   | (the game's text)     Frame  __/\_   |
    //   |                       Draws  ______  |
    //   | FPS, draws, passes...                |
    //   +--------------------------------------+
    class RetroStats
    {
    public:
        explicit RetroStats(retroeng::render::Renderer& engine);

        // Draws them over the next frame, below top (a share of its height, 0 to 1).
        void Show(float top);

        // The frame is over: samples its figures while they're shown.
        void EndFrame();

    private:
        using Clock = std::chrono::steady_clock;

        // The table's text is made again this often.
        static constexpr std::chrono::milliseconds Refresh{250};
        static constexpr int MaxScale = 4;

        retroeng::render::Renderer& _engine;
        retroeng::render::DebugOverlayView _view;
        retroeng::render::StatsBlock _stats;
        retroeng::devtools::OverlayFrame _frame;
        Clock::time_point _made{};
        float _top = 0;
        int _presented = 0;
        bool _shown = false;

        // Not shown for a frame: the graphs start again when next asked for.
        void Restart();
        void Draw(retroeng::render::Resolution window);
        // The largest scale at which the table and the graphs fit.
        int Fit(retroeng::render::Resolution window);
    };
}
