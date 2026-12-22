#include "engine/render/Renderer.h"

#include "engine/platform/Window.h"

#include <SDL3/SDL.h>

#if defined(MDK_RETROENG)
#include <retroeng/render/renderer.h>
#endif

namespace Mdk::Engine::Render
{
    // The canvas and the frame's size: the same whichever renderer draws them.

    Vector2 Renderer::CanvasPoint(float x, float y) const
    {
#if defined(MDK_RETROENG)
        // The eye's half the point falls in, the viewer's lens undone.
        if (StereoMode != Stereo::Off)
        {
            const auto point = _engine->canvas_point(x, y);
            return Vector2(point.x, point.y);
        }
#endif

        int width = 0;
        int height = 0;
        SDL_GetWindowSize(_window.Handle(), &width, &height);
        return height <= 0 ? Vector2::Zero() : Vector2(x, y) * (CanvasHeight / static_cast<float>(height));
    }

    RectangleF Renderer::CanvasSafeArea() const
    {
        const RectangleF canvas{0.0f, 0.0f, CanvasWidth(), CanvasHeight};
        const auto [width, height] = _window.Size();
        const auto safe = _window.SafeArea();
        if (height <= 0 || safe == RectangleF{0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)})
        {
            return canvas;
        }

        const auto scale = CanvasHeight / static_cast<float>(height);
        return RectangleF::FromLTRB(safe.Left() * scale, safe.Top() * scale,
            canvas.Right() - (static_cast<float>(width) - safe.Right()) * scale, canvas.Bottom() - (static_cast<float>(height) - safe.Bottom()) * scale);
    }

    int Renderer::AutoPercent(uint width, uint height)
    {
        const auto pixels = static_cast<float>(width) * static_cast<float>(height);
        if (pixels <= 0.0f)
        {
            return FullScale;
        }

        return Math::Clamp(ToInt(FullScale * MathF::Sqrt(AutoPixels / pixels)), MinAutoScale, FullScale);
    }

    float Renderer::AspectRatio() const
    {
        return StereoModes::EyeAspect(StereoMode, _targetHeight == 0 ? 4.0f / 3.0f : static_cast<float>(_targetWidth) / static_cast<float>(_targetHeight));
    }
}
