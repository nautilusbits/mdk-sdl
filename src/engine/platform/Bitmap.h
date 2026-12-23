#pragma once

#include <optional>
#include <string>
#include <vector>

#include "core/DotNet.h"

namespace Mdk::Engine::Platform
{
    // A BMP file's pixels (the renderer's screenshots) as RGBA8 rows, top first.
    struct Bitmap
    {
        int Width = 0;
        int Height = 0;
        std::vector<byte> Rgba;

        // The file's image, or none when it can't be read.
        static std::optional<Bitmap> Load(const std::string& path);
    };
}
