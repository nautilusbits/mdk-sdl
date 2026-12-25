#pragma once

#include <span>
#include <vector>

#include "core/DotNet.h"

namespace Mdk::Game::Level
{
    // A surface's relief guessed from its colours: bright texels stand out, dark ones lie deep,
    // so lights from the side pick out panels, rivets and cracks.
    //   colours ─► luminance ─► blurred (the painted grain stays flat) ─► slopes ─► normals
    struct ReliefMap
    {
        // How deep black lies under white, in texels of the game's own texture.
        static constexpr float Depth = 6.f;
        // How far the heights are evened out, a share of the game's own texel.
        static constexpr float EvenOut = 0.5f;
        // The painted surfaces are dull: no highlights from the guess.
        static constexpr byte Roughness = 255;

        // The normals of a tiling picture (RGBA8) scale times its original's size, as the engine
        // takes them: RGBA8, x along the columns, y down the rows, z out of the surface, roughness as alpha.
        static std::vector<byte> Of(std::span<const byte> rgba, int width, int height, int scale);
    };
}
