#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "core/Numerics.h"

namespace Mdk::Engine::Render
{
    // A debug line's colour: plain, quiet (headings) or bright (names).
    enum class DebugTone { Text, Dim, Mark };

    struct DebugLine
    {
        std::string Text;
        DebugTone Tone = DebugTone::Text;

        bool operator==(const DebugLine&) const = default;
    };

    // Lines on a dark box over a point of the world; the first is always dim.
    struct DebugTag
    {
        Vector3 At;
        std::vector<DebugLine> Lines;
    };

    enum class DebugSide { Left, Right };

    enum class DebugGraphs { Off, On };

    // The developer tools' figures over a frame, in RetroEng's fixed-width font:
    //   +-----------------------------------------+
    //   | Lines (Side)            Graphs  __/\_   |
    //   | (the first is dim)              ______  |
    //   |          [Tags at their points]         |
    //   +-----------------------------------------+
    struct DebugPanel
    {
        std::vector<DebugLine> Lines;
        DebugSide Side = DebugSide::Left;
        DebugGraphs Graphs = DebugGraphs::Off;
        std::vector<DebugTag> Tags;
        // Where it starts, in canvas units (under the console).
        float Top = 0;
        // The most of the window's width the lines may take when they can be smaller.
        float Share = 1;
    };

    // Text of a fixed width, so nothing moves when a value grows.
    struct DebugFormat
    {
        // Right-aligned; fewer decimals, then thousands (k) and millions (M) to fit.
        static std::string Number(double value, int width, int decimals = 0);

        // Left-aligned, cut or padded.
        static std::string Text(std::string_view text, int width);
    };
}
