#pragma once

#include <array>
#include <span>
#include <unordered_map>
#include <vector>

#include "core/DotNet.h"
#include "core/Numerics.h"
#include "engine/render/Glows.h"
#include "game/scripts/Debris.h"

namespace Mdk::Game::Objects
{
    // The enhanced look's sparks of a hit, in place of the original's small triangles. The game's
    // spark still flies and bounces; it is drawn as an ember, with a burst thrown where it began.
    //   Debris::Piece (spark) ──► new? ──► burst: flash, short sparks ─► Lights()
    //                        └──────────► ember along its way ────────┘
    //   an alien's slime: long drops (Drops()) with a glowing core (Lights()), a torn mist, and
    //   the bullet's own few hot sparks. Nothing round: discs looked like glass beads.
    class HitSparks
    {
    public:
        using Piece = Scripts::Debris::Piece;

        // A new frame, at a time in ticks.
        void Begin(float now);

        // A live spark, tick of the way through its tick (0-1), in its palette colour (linear).
        void Add(const Piece& piece, Vector3 colour, float tick);

        // The frame's end: forgets the sparks that are gone.
        void End();

        // Drawn over the scene by alpha.
        std::span<const Engine::Render::Glow> Drops() const { return _drops; }

        // Added to the scene.
        std::span<const Engine::Render::Glow> Lights() const { return _lights; }

        // What flies: an alien's slime (green, blue without gore), or hot metal and stone.
        enum class Stuff { Slime, Hot };

        static Stuff StuffOf(const Piece& piece);

    private:
        static constexpr int Motes = 5;
        // A hit throws 16 of the game's sparks. Of a slime one's motes, this many are the bullet's hot sparks.
        static constexpr int HotMotes = 1;
        // Ticks (30 a second).
        static constexpr float FlashTicks = 3.f;
        static constexpr float MistTicks = 8.f;
        static constexpr float MoteTicksMin = 5.f;
        static constexpr float MoteTicksMax = 13.f;
        static constexpr float EmberTicks = 36.f;
        // Units, and units per tick.
        static constexpr float FlashSize = 0.9f;
        static constexpr float MistSize = 1.3f;
        // Picks the mist's lumps.
        static constexpr float Lumps = 97.f;
        static constexpr float MistCover = 0.12f;
        static constexpr float MoteWidth = 0.09f;
        static constexpr float EmberWidth = 0.13f;
        static constexpr float DropWidth = 0.34f;
        static constexpr float SplashWidth = 0.24f;
        // Slime is brighter than its palette colour, its core more: it was lost before the walls.
        static constexpr float SlimeShine = 1.7f;
        static constexpr float CoreShine = 2.6f;
        static constexpr float CoreWidth = 0.45f;
        static constexpr float MoteSpeedMin = 0.15f;
        static constexpr float MoteSpeedMax = 0.75f;
        // The air stops a spark by e in 1 / Drag ticks.
        static constexpr float Drag = 0.12f;
        // A streak shows the way of this many ticks, and is at least so many times as long as wide.
        static constexpr float Trail = 1.6f;
        static constexpr float Stretch = 3.5f;
        // Its blunt bright end gets a short point: this share of its length.
        static constexpr float Nose = 0.35f;

        struct Mote
        {
            Vector3 Way;
            float Speed = 0;
            float Ticks = 0;
        };

        // A spark as first seen. Pieces are used again: more ticks left than before is a new one.
        struct Burst
        {
            Vector3 At;
            float Start = 0;
            int TicksLeft = 0;
            bool Seen = false;
            std::array<Mote, Motes> Thrown;
        };

        Random _rng;
        float _now = 0;
        std::unordered_map<const Piece*, Burst> _bursts;
        std::vector<Engine::Render::Glow> _drops;
        std::vector<Engine::Render::Glow> _lights;

        Burst& BurstOf(const Piece& piece, float tick);

        // A drop or a spark by how much of its life is gone.
        void AddStreak(Vector3 at, Vector3 velocity, float width, float gone, Stuff stuff, Vector3 colour);

        float Between(float min, float max) { return min + (max - min) * _rng.NextSingle(); }
    };
}
