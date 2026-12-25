#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "core/DotNet.h"
#include "core/Numerics.h"
#include "engine/render/Glows.h"
#include "game/objects/MdkObject.h"
#include "game/scripts/Effects.h"

namespace Mdk::Game::Objects
{
    // The enhanced look's fire and shots as soft particles, in place of the original's animated
    // sprites. An explosion's burst begins with its object and outlives it (the smoke); the rest
    // is worked out anew each frame.
    //   explosion object ──► Burst (its motes thrown once) ──► flash, fire, sparks ─► Fire()
    //                                                     └──► smoke ─────────────► Smoke()
    //   projectile (bolt) ──► halo along it ─────────────────────────────────────► Fire()
    //   spawn_box "FIRE" ──► flames rising over its foot ────────────────► Fire(), Smoke()
    //   pieces' trail ──► a glowing puff, cooling to smoke ──────────────► Fire(), Smoke()
    //   Kurt's gun ──► a star of flame at its end ───────────────────────────────► Fire()
    class FireParticles
    {
    public:
        using ObjectList = std::span<const std::shared_ptr<MdkObject>>;
        // Where an object is drawn (between ticks).
        using PlaceOf = std::function<Vector3(MdkObject&)>;
        using EffectList = std::span<const std::shared_ptr<Scripts::Effects::Effect>>;

        // Whether particles stand for an object: an explosion's sprite, the grunts' flat bolt.
        static bool Replaces(const MdkObject& obj);

        // Whether a spawn_box object is a fire.
        static bool IsFire(const MdkObject& box);

        // The light (linear) of a shot, or null when it doesn't glow (missiles, thrown things).
        static std::optional<Vector3> ShotLight(const MdkObject& obj);

        // This frame's particles: tick is the scripts' tick, now the time drawn (in ticks, up to
        // one before it).
        void Update(ObjectList objects, int tick, float now, const PlaceOf& place);

        // The way the eye looks, before Update: tongues stand upright, edges and no fire to an eye
        // looking down on them.
        void SeenAlong(Vector3 forward) { _upright = 1.f - forward.Z * forward.Z; }

        // The fires among the spawn_box objects, after Update.
        void AddFires(ObjectList boxes, float now);

        // The pieces' trails among the effects, after Update; alpha: how far into the tick.
        void AddTrails(EffectList effects, float alpha);

        // A gun's flash this frame, after Update: its end, the way it points, the flash's number.
        void AddMuzzle(Vector3 at, Vector3 way, int frame);

        // Drawn over the scene by alpha, before the fire.
        std::span<const Engine::Render::Glow> Smoke() const { return _smoke; }

        // Added to the scene.
        std::span<const Engine::Render::Glow> Fire() const { return _fire; }

        // The flames' bodies, under the smoke: they cover what is behind them, or a bright sky would
        // wash them out.
        std::span<const Engine::Render::Glow> Flames() const { return _flames; }

        // The hot air over explosions and fires, bending what is behind it.
        std::span<const Engine::Render::Glow> Haze() const { return _haze; }

    private:
        // The original's explosion sprite is about this far from its middle to its edge at scale 1.
        static constexpr float Reach = 7.f;
        // Bursts at once; an explosion beyond them waits for a free one.
        static constexpr size_t MostBursts = 32;
        // Ticks (30 a second): the flash, the fire's shortest and longest, the smoke's end.
        static constexpr float FlashTicks = 3.f;
        static constexpr float FireTicksMin = 14.f;
        static constexpr float FireTicksMax = 27.f;
        static constexpr float SmokeStart = 4.f;
        static constexpr float SmokeTicksMin = 28.f;
        static constexpr float SmokeTicksMax = 58.f;
        static constexpr float SparkTicksMin = 10.f;
        static constexpr float SparkTicksMax = 26.f;
        static constexpr int FlameCount = 60;
        static constexpr int Puffs = 20;
        static constexpr int Sparks = 18;
        static constexpr float TicksPerSecond = 30.f;
        // Units per tick, per unit of scale; the sparks fall as the game's pieces do.
        static constexpr float SparkSpeedMin = 0.7f;
        static constexpr float SparkSpeedMax = 1.9f;
        static constexpr float SparkFall = 64.f / (TicksPerSecond * TicksPerSecond);
        static constexpr float SparkWidth = 0.16f;
        // A streak shows the way of this many ticks.
        static constexpr float SparkTrail = 1.6f;
        // How fast a flame is stopped by the air: most of its way in the first ticks.
        static constexpr float Drag = 0.22f;
        static constexpr float FireRise = 0.05f;
        static constexpr float SmokeRise = 0.11f;
        // An explosion's hot air: ticks it shakes, the first of them coming, its strength, its size in
        // explosions and how far it rises in them.
        static constexpr float HazeTicks = 42.f;
        static constexpr float HazeComes = 3.f;
        static constexpr float HazeStrength = 0.8f;
        static constexpr float HazeSize = 2.6f;
        static constexpr float HazeRise = 0.7f;
        // A fire's: strength, its size and its height over the foot in fires.
        static constexpr float BoxHazeStrength = 0.5f;
        static constexpr float BoxHazeWidth = 1.2f;
        static constexpr float BoxHazeTall = 1.6f;
        static constexpr float BoxHazeUp = 1.3f;
        // A shot's halo and the bolt's hot core: units across and along it.
        static constexpr float HaloWidth = 3.2f;
        static constexpr float HaloLength = 13.f;
        static constexpr float HaloStrength = 0.3f;
        static constexpr float CoreWidth = 1.5f;
        static constexpr float CoreLength = 9.f;
        static constexpr float CoreStrength = 4.f;
        // A bolt's white-hot tip, this far from its middle.
        static constexpr float HeadWidth = 0.8f;
        static constexpr float HeadLength = 3.5f;
        static constexpr float HeadAhead = 2.f;
        static constexpr float HeartSize = 3.5f;

        // A fire's flames and smoke, their ticks from its foot to their end.
        static constexpr std::string_view FireTexture = "FIRE";
        static constexpr int BoxFlames = 12;
        static constexpr int BoxPuffs = 5;
        // Fires burning at once, the rest out: a level has a few.
        static constexpr int MostFires = 64;
        // Its sheets of tongues.
        static constexpr int BoxSheets = 3;
        static constexpr float BoxFlameTicksMin = 12.f;
        static constexpr float BoxFlameTicksMax = 24.f;
        static constexpr float BoxPuffTicks = 55.f;
        // XC leaves these where he charges. Their script counts their only second in its first
        // variable: they catch, burn and die down.
        static constexpr float BoxSeconds = 1.f;
        static constexpr float BoxStart = 0.35f;
        static constexpr float BoxCatch = 0.2f;
        static constexpr float BoxDying = 0.5f;
        // A trail's puff: units across, new and old.
        static constexpr float TrailNew = 0.55f;
        static constexpr float TrailOld = 1.5f;
        // A gun's flash: units.
        static constexpr float MuzzleHalo = 2.f;
        static constexpr float MuzzleCore = 1.1f;
        static constexpr float MuzzleLength = 3.f;
        static constexpr float MuzzleSide = 1.5f;
        static constexpr float MuzzleWidth = 0.45f;
        static constexpr int MuzzleSpikes = 5;

        enum class Kind { Flame, Puff, Spark };

        // A particle as thrown: what differs between them, made once.
        struct Mote
        {
            Kind Is = Kind::Flame;
            Vector3 Way;
            float Speed = 0;
            float Size = 0;
            float Ticks = 0;
            float Spin = 0;
            float Seed = 0;
        };

        struct Burst
        {
            std::weak_ptr<MdkObject> Owner;
            Vector3 Position;
            float Scale = 1;
            // The tick it began at.
            float Start = 0;
            std::vector<Mote> Motes;
        };

        Random _rng;
        // How much of the tongues shows (1: the eye looks level, 0: straight down).
        float _upright = 1.f;
        std::vector<Burst> _bursts;
        std::vector<Engine::Render::Glow> _smoke;
        std::vector<Engine::Render::Glow> _fire;
        std::vector<Engine::Render::Glow> _flames;
        std::vector<Engine::Render::Glow> _haze;

        void Begin(const std::shared_ptr<MdkObject>& obj, int tick);

        void Add(const Burst& burst, float age);

        void AddMote(const Burst& burst, const Mote& mote, float age);

        void AddShot(MdkObject& obj, Vector3 light, Vector3 at);

        bool HasBurst(const std::shared_ptr<MdkObject>& obj) const;

        float Between(float min, float max) { return min + (max - min) * _rng.NextSingle(); }

        // Two streaks head to head: a streak alone ends square at its bright head.
        //   (tail ──►|◄── tail)
        void AddSpindle(Vector3 at, float width, Vector4 colour, Vector3 axis);

        // How much a box burns by its age: 0 out, 1 full.
        static float Burning(const MdkObject& box);

        void AddFire(const MdkObject& box, float now);

        // A flame's light by how much of its life is gone: white-yellow, orange, dark red.
        static Vector3 FireLight(float gone);

        // The shaking air over a burst.
        void AddHaze(const Burst& burst, float age);
    };
}
