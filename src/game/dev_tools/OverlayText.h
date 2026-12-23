#pragma once

#include <string>
#include <vector>

#include "engine/diagnostics/Profiler.h"
#include "engine/diagnostics/Zones.h"
#include "engine/render/DebugPanel.h"
#include "engine/render/Renderer.h"
#include "game/dev_tools/ICommandTarget.h"

namespace Mdk::Game::DevTools
{
    // The program's memory: the GC heap, the working set and the collections per generation.
    struct MemorySample
    {
        long long GcHeap = 0;
        long long WorkingSet = 0;
        std::vector<int> Collections;

        bool operator==(const MemorySample&) const = default;

        // C++ has no GC: the heap is 0 and there are no collections; the working set is the process's.
        static MemorySample Now();
    };

    // What the debug overlay's table shows: the last second's frames, the zones, draws, memory,
    // the GPU and display (System), and the screen's own lines (a menu's name, the level's Kurt).
    struct OverlaySample
    {
        Engine::Diagnostics::FrameSummary Frames;
        std::vector<Engine::Diagnostics::ZoneTime> Zones;
        Engine::Render::RenderStats Render;
        Engine::Render::RenderFigures Figures;
        MemorySample Memory;
        std::vector<std::string> Screen;
        // The GPU's and the display's lines (TechInfo.Overlay).
        std::vector<std::string> System;
    };

    // A level's figures for its lines.
    struct LevelSample
    {
        Placement Kurt;
        // The other arena in play, "" for none.
        std::string Second;
        std::string State;
        int Health = 0;
        Switch God = Switch::Off;
        Switch Noclip = Switch::Off;
        int Objects = 0;
        // The enemies alive in the level, and Kurt's kills of those created so far.
        int Alive = 0;
        int Kills = 0;
        int Enemies = 0;
    };

    // The debug overlay's table: values keep their columns and zones their rows, so nothing moves.
    //   GPU NVIDIA GeForce RTX 3060, Vulkan
    //   FPS          60   frame    16.7 ms avg    18.2 ms max
    //   GAME                    ms   x  RENDER                  ms   x  ENHANCED LOOK ...
    //   Physics               0.40   1  Render                0.30   1  Render enhanced ...
    //   Memory    working set   80.0 MB  GPU textures   300    60.0 MB ...
    //   Render    draws    120  triangles      4500  GPU wait   4.1 ms ...
    //   Draws/tri scene  100/   4000  shadows ...
    //   Display   window 1280x960 windowed, target 1280x960, B8G8R8A8_UNORM, VSYNC
    //   Level       6  arena ARENA_2 ...
    //   Enemies   alive   7 ...
    //   Kurt          1.00     -2.50 ...
    struct OverlayText
    {
        static std::vector<Engine::Render::DebugLine> Lines(const OverlaySample& sample);

        // The FPS line, of the last second's frames; `gpuBytes`: the textures and meshes.
        //    60 FPS   16.7 ms    120 draws      4500 triangles    80.0 MB GPU
        static std::string Fps(const Engine::Diagnostics::FrameSummary& frames, const Engine::Render::RenderStats& render, long long gpuBytes);

        // The FPS line and the working set (the console's stats).
        static std::string Stats(const Engine::Diagnostics::FrameSummary& frames, const Engine::Render::RenderStats& render, long long gpuBytes,
            const MemorySample& memory);

        // A level's lines: the level, its enemies, Kurt.
        static std::vector<std::string> Level(const LevelSample& level);
    };
}
