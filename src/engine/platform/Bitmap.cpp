#include "engine/platform/Bitmap.h"

#include <cstring>

#include <SDL3/SDL.h>

namespace Mdk::Engine::Platform
{
    std::optional<Bitmap> Bitmap::Load(const std::string& path)
    {
        constexpr int Channels = 4;
        SDL_Surface* file = SDL_LoadBMP(path.c_str());
        if (file == nullptr)
        {
            return std::nullopt;
        }

        SDL_Surface* surface = SDL_ConvertSurface(file, SDL_PIXELFORMAT_RGBA32);
        SDL_DestroySurface(file);
        if (surface == nullptr)
        {
            return std::nullopt;
        }

        // The surface's rows may be padded.
        Bitmap image{surface->w, surface->h, {}};
        size_t stride = static_cast<size_t>(image.Width) * Channels;
        image.Rgba.resize(stride * image.Height);
        for (int y = 0; y < image.Height; y++)
        {
            std::memcpy(image.Rgba.data() + stride * y, static_cast<const byte*>(surface->pixels) + static_cast<size_t>(surface->pitch) * y, stride);
        }

        SDL_DestroySurface(surface);
        return image;
    }
}
