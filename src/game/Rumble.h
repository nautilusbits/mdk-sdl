#pragma once

#include <optional>
#include <vector>

#include "core/Numerics.h"
#include "game/kurt/Kurt.h"

namespace Mdk::Game
{
    // What the gamepad's motors do now (0-1): low the heavy slow one, high the light fast one.
    struct Motors
    {
        float Low = 0;
        float High = 0;

        bool operator==(const Motors&) const = default;
    };

    // The gamepad's vibration: watches Kurt each step and hears of explosions and shakes; the
    // game itself knows nothing of it. Pulses running at once don't add up, the strongest wins (a
    // pad knows only its last command, so the gun's buzz would cut an explosion short).
    //   gun      ▂▂▂▂▂▂▂▂▂▂
    //   explosion   ▇▇▇▇       ──► ▂▂▂▇▇▇▇▂▂▂ ──► the pad, when it changes
    class Rumble
    {
    public:
        // The pad stops by itself this long after the last command (the game paused or hung);
        // longer than Refresh.
        static constexpr int HoldMilliseconds = 400;

        // A pulse of some seconds.
        void Add(Motors motors, float seconds);

        // Kurt lost health.
        void Hurt(int damage);

        // An explosion of a size (1: a small one) this far from Kurt.
        void Explode(float scale, float distance);

        // The camera shakes (FollowCamera::RaiseShake's amount).
        void Shake(float amount);

        // What Kurt did since the last step: shots, wounds, landings, falls, the chute.
        void Watch(const Kurt::Kurt& kurt);

        // A step of time: the motors to send, or none while the pad needn't hear.
        std::optional<Motors> Step(float delta);

    private:
        struct Pulse
        {
            Motors Power;
            float Left = 0;
        };

        // Kurt as last seen.
        struct Seen
        {
            Kurt::Kurt::State State{};
            int Health = 0;
            int Clip = 0;
            int Ammo = 0;
            bool Sniping = false;
        };

        // The same command again after this long, as the pad stops by itself.
        static constexpr float Refresh = 0.2f;

        static constexpr Motors Gun{0.12f, 0.35f};
        static constexpr Motors SuperGun{0.35f, 0.6f};
        // Renewed each step while the gun fires.
        static constexpr float GunSeconds = 0.05f;
        static constexpr Motors SniperShot{0.5f, 0.8f};
        static constexpr float SniperSeconds = 0.12f;
        static constexpr Motors Chute{0.15f, 0.4f};
        static constexpr float ChuteSeconds = 0.15f;
        static constexpr Motors Landing{0.25f, 0.1f};
        static constexpr float LandingSeconds = 0.08f;
        static constexpr Motors HardLanding{1.f, 0.6f};
        static constexpr float HardLandingSeconds = 0.35f;
        static constexpr Motors Knock{0.8f, 0.5f};
        static constexpr float KnockSeconds = 0.3f;
        static constexpr Motors Death{1.f, 1.f};
        static constexpr float DeathSeconds = 0.8f;

        // A wound: from HurtLeast, full at HurtFull health lost.
        static constexpr float HurtLeast = 0.35f;
        static constexpr float HurtFull = 20.f;
        static constexpr float HurtSeconds = 0.2f;

        // An explosion fades with the distance to nothing at ExplosionReach, times its size.
        static constexpr float ExplosionReach = 60.f;
        static constexpr float ExplosionMost = 4.f;
        static constexpr float ExplosionSeconds = 0.35f;
        static constexpr float ExplosionHigh = 0.6f;

        // The strongest shake of the game and how long it feels per unit.
        static constexpr float ShakeFull = 5.f;
        static constexpr float ShakeSeconds = 0.12f;

        std::vector<Pulse> _pulses;
        std::optional<Seen> _seen;
        Motors _sent;
        float _sinceSent = 0;

        void Enter(Kurt::Kurt::State state);
    };
}
