#include "game/objects/HitSparks.h"

#include <utility>

namespace Mdk::Game::Objects
{
    using Engine::Render::Glow;

    HitSparks::Stuff HitSparks::StuffOf(const Piece& piece)
    {
        // The palette colours the game makes slime in (ScriptRuntime's flesh sparks).
        constexpr int Green = 3;
        constexpr int Blue = 13;
        return piece.ColourBase == Green || piece.ColourBase == Blue ? Stuff::Slime : Stuff::Hot;
    }

    void HitSparks::Begin(float now)
    {
        _now = now;
        _drops.clear();
        _lights.clear();
    }

    void HitSparks::End()
    {
        std::erase_if(_bursts, [](auto& entry) { return !std::exchange(entry.second.Seen, false); });
    }

    HitSparks::Burst& HitSparks::BurstOf(const Piece& piece, float tick)
    {
        const auto [found, isNew] = _bursts.try_emplace(&piece);
        auto& burst = found->second;
        if (isNew || piece.Ticks > burst.TicksLeft || burst.Start > _now)
        {
            burst.At = piece.CenterAt(tick);
            burst.Start = _now;

            // Mostly the way the game's spark flies.
            const auto speed = piece.Velocity.Length();
            const auto ahead = speed > 0.f ? piece.Velocity / speed : Vector3::UnitZ();
            for (auto& mote : burst.Thrown)
            {
                const Vector3 aside(Between(-1.f, 1.f), Between(-1.f, 1.f), Between(-1.f, 1.f));
                mote = Mote{ahead * 0.6f + aside, Between(MoteSpeedMin, MoteSpeedMax), Between(MoteTicksMin, MoteTicksMax)};
            }
        }

        burst.TicksLeft = piece.Ticks;
        burst.Seen = true;
        return burst;
    }

    void HitSparks::Add(const Piece& piece, Vector3 colour, float tick)
    {
        const auto& burst = BurstOf(piece, tick);
        const auto age = _now - burst.Start;
        const auto stuff = StuffOf(piece);

        if (stuff == Stuff::Slime)
        {
            colour = colour * SlimeShine;
        }

        // The game's own spark.
        AddStreak(piece.CenterAt(tick), piece.Velocity, stuff == Stuff::Slime ? DropWidth : EmberWidth, age / EmberTicks, stuff, colour);

        if (stuff == Stuff::Hot && age < FlashTicks)
        {
            const auto left = 1.f - age / FlashTicks;
            _lights.push_back(Glow{burst.At, FlashSize, Vector4(Vector3(2.f, 1.3f, 0.6f) * left, 1.f)});
        }

        if (stuff == Stuff::Slime && age < MistTicks)
        {
            const auto gone = age / MistTicks;
            const auto& any = burst.Thrown.front();
            _drops.push_back(Glow{burst.At, MistSize * (0.5f + gone), Vector4(colour, MistCover * (1.f - gone)), any.Ticks, any.Speed * Lumps});
        }

        for (int i = 0; i < Motes; i++)
        {
            const auto& mote = burst.Thrown[i];
            const auto made = i < HotMotes ? Stuff::Hot : stuff;
            const auto slowed = MathF::Exp(-Drag * age);
            const auto fall = Vector3::UnitZ() * (Scripts::Debris::Gravity * age);
            const auto at = burst.At + mote.Way * (mote.Speed * (1.f - slowed) / Drag) - fall * (age * 0.5f);
            AddStreak(at, mote.Way * (mote.Speed * slowed) - fall, made == Stuff::Slime ? SplashWidth : MoteWidth, age / mote.Ticks, made, colour);
        }
    }

    void HitSparks::AddStreak(Vector3 at, Vector3 velocity, float width, float gone, Stuff stuff, Vector3 colour)
    {
        if (gone >= 1.f)
        {
            return;
        }

        const auto speed = velocity.Length();
        const auto ahead = speed > 0.f ? velocity / speed : -Vector3::UnitZ();
        const auto axis = ahead * MathF::Max(speed * Trail, width * Stretch);
        const auto nose = axis * -Nose;
        const auto left = 1.f - gone * gone;
        if (stuff == Stuff::Slime)
        {
            // A drop thins as it goes instead of turning to glass.
            const auto thin = width * (0.4f + 0.6f * left);
            _drops.push_back(Glow{at, thin, Vector4(colour, 1.f), 0.f, 0.f, axis});
            _drops.push_back(Glow{at + axis * ((1.f + Nose) * 0.5f), thin, Vector4(colour, 1.f), 0.f, 0.f, nose});
            _lights.push_back(Glow{at, thin * CoreWidth, Vector4(colour * (CoreShine * left), 1.f), 0.f, 0.f, axis});
            return;
        }

        // White-yellow, cooling to dark orange.
        const auto light = Vector3::Lerp(Vector3(3.2f, 2.f, 0.9f), Vector3(1.3f, 0.28f, 0.04f), gone) * left;
        _lights.push_back(Glow{at, width, Vector4(light, 1.f), 0.f, 0.f, axis});
    }
}
