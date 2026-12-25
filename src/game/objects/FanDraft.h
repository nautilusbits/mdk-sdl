#pragma once

#include <span>
#include <vector>

#include "core/Numerics.h"
#include "engine/render/Glows.h"
#include "game/scripts/Fans.h"

namespace Mdk::Game::Objects
{
    // The enhanced look's air over a blowing fan: embers and dust carried up its box. The
    // original's one spark in 8 ticks hardly shows it blows. A mote's place comes from the time
    // alone, so the game's random numbers and its saves stay as they were.
    //      · ' ·      thin out towards the top
    //     ' | ' |
    //     | ' | '     streaks, longer the faster it blows
    //    ▒▒▒▒▒▒▒▒▒    the grate
    class FanDraft
    {
    public:
        // A new frame, at a time in ticks.
        void Begin(float now);

        void Add(const Scripts::Fans::Column& column);

        // Drawn over the scene by alpha: they show before a bright wall too.
        std::span<const Engine::Render::Glow> Motes() const { return _motes; }

        // Added to the scene: the embers' glow.
        std::span<const Engine::Render::Glow> Lights() const { return _lights; }

        // The blown air, bending what is behind it a little.
        std::span<const Engine::Render::Glow> Haze() const { return _haze; }

        // How many motes a fan of this size keeps in the air.
        static int CountOf(const Scripts::Fans::Column& column);

    private:
        static constexpr float TicksPerSecond = 30.f;
        // Units of grate a mote stands for, and the most and least of them.
        static constexpr float AreaPerMote = 3.f;
        static constexpr int MotesMin = 40;
        static constexpr int MotesMax = 220;
        // Every so many-th mote is an ember, the others dust.
        static constexpr int EmberEvery = 3;
        // Units a second: slower than the fan's own, the eye must follow them.
        static constexpr float SpeedMin = 10.f;
        static constexpr float SpeedMax = 34.f;
        // Units a mote rises before it is gone.
        static constexpr float ReachMax = 45.f;
        static constexpr float ReachMin = 0.1f;
        // Units across, and the way (seconds) a streak shows.
        static constexpr float EmberWidth = 0.34f;
        static constexpr float DustWidth = 0.3f;
        static constexpr float Trail = 0.07f;
        // Swings aside: units, and turns on its way.
        static constexpr float Sway = 0.6f;
        static constexpr float SwayTurns = 1.5f;

        // The shaking air: its strength, and its height in widths of the grate.
        static constexpr float HazeStrength = 0.3f;
        static constexpr float HazeTall = 1.4f;
        // Seconds its clock turns over: a long game's would run out of digits.
        static constexpr float HazeClock = 100.f;

        float _now = 0;
        std::vector<Engine::Render::Glow> _motes;
        std::vector<Engine::Render::Glow> _lights;
        std::vector<Engine::Render::Glow> _haze;

        // An even number in 0-1 for a mote's n-th way up.
        static float Chance(uint mote, uint way, uint use);

        // The shaking air over a column's grate, up to reach units high.
        void AddHaze(const Scripts::Fans::Column& column, float reach);
    };
}
