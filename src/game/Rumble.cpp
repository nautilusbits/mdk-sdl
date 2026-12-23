#include "game/Rumble.h"

#include <algorithm>

#include "core/DotNet.h"
#include "game/kurt/Inventory.h"
#include "game/kurt/Scope.h"

namespace Mdk::Game
{
    using State = Kurt::Kurt::State;

    void Rumble::Add(Motors motors, float seconds)
    {
        _pulses.push_back(Pulse{motors, seconds});
    }

    void Rumble::Hurt(int damage)
    {
        if (damage <= 0)
        {
            return;
        }

        auto power = MathF::Min(HurtLeast + (1.f - HurtLeast) * damage / HurtFull, 1.f);
        Add(Motors{power, power}, HurtSeconds);
    }

    void Rumble::Explode(float scale, float distance)
    {
        auto reach = ExplosionReach * Math::Clamp(scale, 1.f, ExplosionMost);
        auto power = 1.f - distance / reach;
        if (power <= 0.f)
        {
            return;
        }

        Add(Motors{power, power * ExplosionHigh}, ExplosionSeconds);
    }

    void Rumble::Shake(float amount)
    {
        auto power = Math::Clamp(amount / ShakeFull, 0.f, 1.f);
        Add(Motors{power, power / 2.f}, amount * ShakeSeconds);
    }

    void Rumble::Watch(const Kurt::Kurt& kurt)
    {
        Seen now{kurt.Current, kurt.Health, kurt.Scope->ClipRounds, kurt.Inventory->SelectedAmmo, kurt.Sniping};
        auto was = _seen.value_or(now);
        _seen = now;

        if (kurt.Firing)
        {
            Add(kurt.Inventory->SuperChainGun > 0 ? SuperGun : Gun, GunSeconds);
        }

        // Another ammo empties the clip too.
        if (now.Sniping && was.Sniping && now.Ammo == was.Ammo && now.Clip < was.Clip)
        {
            Add(SniperShot, SniperSeconds);
        }

        Hurt(was.Health - now.Health);
        if (now.State != was.State)
        {
            Enter(now.State);
        }
    }

    void Rumble::Enter(State state)
    {
        switch (state)
        {
            case State::Chute:
                Add(Chute, ChuteSeconds);
                break;
            case State::Land:
                Add(Landing, LandingSeconds);
                break;
            case State::HardLand:
                Add(HardLanding, HardLandingSeconds);
                break;
            case State::Knocked:
                Add(Knock, KnockSeconds);
                break;
            case State::Dead:
                Add(Death, DeathSeconds);
                break;
            default:
                break;
        }
    }

    std::optional<Motors> Rumble::Step(float delta)
    {
        Motors now;
        for (auto& pulse : _pulses)
        {
            now.Low = MathF::Max(now.Low, pulse.Power.Low);
            now.High = MathF::Max(now.High, pulse.Power.High);
            pulse.Left -= delta;
        }

        std::erase_if(_pulses, [](const Pulse& pulse) { return pulse.Left <= 0.f; });

        _sinceSent += delta;
        auto isStill = now == Motors{};
        if (now == _sent && (isStill || _sinceSent < Refresh))
        {
            return std::nullopt;
        }

        _sent = now;
        _sinceSent = 0.f;
        return now;
    }
}
