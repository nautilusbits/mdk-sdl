#pragma once

#include <chrono>
#include <optional>
#include <vector>

#include <retroeng/core/debug_overlay.h>
#include <retroeng/render/debug_overlay_view.h>
#include <retroeng/render/frame_packet.h>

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
        // The FPS line's text: a font pixel per this many of the window's.
        static constexpr int LinePixels = 480;
        // The table's and the tags': 1.25 at 1080 lines, never under 1; smaller by steps until it fits.
        static constexpr float TextPixels = 864.0f;
        static constexpr float SizeStep = 0.25f;

        retroeng::render::Renderer& _engine;
        retroeng::render::DebugOverlayView _view;
        retroeng::render::StatsBlock _stats;
        const DebugPanel* _panel = nullptr;
        retroeng::devtools::OverlayMargins _margins;
        retroeng::devtools::OverlayFrame _frame;
        retroeng::devtools::OverlayFrame _tag;
        std::optional<retroeng::Mat4> _camera;
        // The engine draws whole sizes only: the next one up is recorded here, laid out in _canvas
        // (the window at that size), and scaled by _shrink into the window.
        retroeng::render::FramePacket _drawn;
        retroeng::render::Resolution _canvas;
        float _shrink = 1;
        std::vector<retroeng::render::Vertex> _vertices;
        std::vector<retroeng::render::UiDraw> _draws;
        // Where something stands already: tags keep off it.
        std::vector<retroeng::render::Rect> _taken;
        int _presented = 0;

        // Graphs not shown for a frame start again when next asked for.
        void Restart();
        void Draw(retroeng::render::Resolution window);
        void Layout(retroeng::render::Resolution window);
        // Sets the text to `size` window pixels a font pixel, and the canvas and margins with it.
        void Resize(float size, retroeng::render::Resolution window);
        // Whether the table and the graphs fit side by side.
        bool Fits() const;
        void DrawTag(const DebugTag& tag);
        bool IsFree(const retroeng::render::Rect& box) const;
        // Hands what was recorded to the engine, scaled.
        void Submit();
    };
}
