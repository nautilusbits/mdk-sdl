#pragma once

#include <chrono>
#include <optional>
#include <vector>

#include <retroeng/core/debug_overlay.h>
#include <retroeng/render/debug_overlay_view.h>

#include "engine/render/DebugPanel.h"

namespace Mdk::Engine::Render
{
    // Draws a DebugPanel with RetroEng's debug overlay, in window pixels (its UI pass).
    //   Show (panel) ──► Aim (the frame's camera) ──► the engine's ui: Draw ──► EndFrame (graphs)
    class RetroDebug
    {
    public:
        explicit RetroDebug(retroeng::render::Renderer& engine);

        // Draws `panel` over the next frame; it must live until then. `margins`: kept clear, as
        // shares of the window's height.
        void Show(const DebugPanel& panel, const retroeng::devtools::OverlayMargins& margins);

        // The camera the tags are seen through; none in stereo (each eye has its own): no tags.
        void Aim(const std::optional<retroeng::Mat4>& viewProjection) { _camera = viewProjection; }

        // The frame is over: samples its figures while the graphs are shown.
        void EndFrame();

    private:
        using Clock = std::chrono::steady_clock;

        static constexpr int MaxScale = 4;
        // The FPS line's and the tags' text: a font pixel per this many of the window's.
        static constexpr int LinePixels = 480;

        retroeng::render::Renderer& _engine;
        retroeng::render::DebugOverlayView _view;
        retroeng::render::StatsBlock _stats;
        const DebugPanel* _panel = nullptr;
        retroeng::devtools::OverlayMargins _margins;
        retroeng::devtools::OverlayFrame _frame;
        retroeng::devtools::OverlayFrame _tag;
        std::optional<retroeng::Mat4> _camera;
        // Where something stands already: tags keep off it.
        std::vector<retroeng::render::Rect> _taken;
        int _presented = 0;

        // Graphs not shown for a frame start again when next asked for.
        void Restart();
        void Draw(retroeng::render::Resolution window);
        void Layout(retroeng::render::Resolution window);
        static int LineScale(retroeng::render::Resolution window);
        // The largest scale at which the table and the graphs fit side by side; 0: none.
        int Fit(retroeng::render::Resolution window);
        void DrawTag(const DebugTag& tag, retroeng::render::Resolution window);
        bool IsFree(const retroeng::render::Rect& box, retroeng::render::Resolution window) const;
    };
}
