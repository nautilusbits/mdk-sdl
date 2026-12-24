#pragma once

#include "core/Numerics.h"

namespace Mdk::Engine::Render
{
    // A soft particle of the enhanced look (fire, smoke, sparks, a shot's glow): a disc turned
    // to the eye, or with an axis a streak along it. It fades where it meets a surface.
    //   disc  (   )     streak  ──axis──►
    struct Glow
    {
        Vector3 Position;
        // Units across.
        float Size = 0;
        // Linear light, may be above 1; the alpha is its cover at the centre.
        Vector4 Colour;
        // A disc's turn (radians) and the number that picks its lumps (0: none, a plain disc).
        float Spin = 0;
        float Seed = 0;
        // Zero: a disc.
        Vector3 Axis;
    };
}
