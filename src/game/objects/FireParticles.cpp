#include "game/objects/FireParticles.h"

#include <algorithm>
#include <cmath>

#include "formats/Model.h"
#include "game/scripts/ScriptMath.h"

namespace Mdk::Game::Objects
{
    using Engine::Render::Glow;

    namespace
    {
        // The grunts' shot: three flat colours, no texture.
        constexpr std::string_view Bolt = "BOLT";

        bool IsBolt(const MdkObject& obj) { return obj.Model != nullptr && obj.Model->Name == Bolt; }

        // A number (0-1) that is always the same for a seed: what is worked out anew each frame
        // must not jump about.
        float Chance(int seed)
        {
            auto h = static_cast<uint>(seed) * 0x9E3779B9u;
            h = (h ^ (h >> 15)) * 0x85EBCA6Bu;
            h = (h ^ (h >> 13)) * 0xC2B2AE35u;
            return static_cast<float>((h ^ (h >> 16)) >> 8) / static_cast<float>(1 << 24);
        }
    }

    bool FireParticles::Replaces(const MdkObject& obj) { return obj.EffectFrames > 0 || IsBolt(obj); }

    bool FireParticles::IsFire(const MdkObject& box)
    {
        return !box.Dead && box.Visible && box.Model != nullptr && box.Model->Name == FireTexture;
    }

    std::optional<Vector3> FireParticles::ShotLight(const MdkObject& obj)
    {
        struct Shot { std::string_view Model; Vector3 Light; };
        // The grunts' bolt, the big star, the Gunta's blades.
        static const Shot Shots[] = {
            {Bolt, {1.f, 0.16f, 0.03f}},
            {"BIGBOLT", {0.12f, 0.35f, 1.f}},
            {"XBG_B1", {1.f, 0.5f, 0.1f}},
        };

        if (obj.Dead || !obj.Visible || obj.Model == nullptr)
        {
            return std::nullopt;
        }

        const auto* shot = std::find_if(std::begin(Shots), std::end(Shots), [&obj](const Shot& s) { return s.Model == obj.Model->Name; });
        return shot != std::end(Shots) ? std::optional(shot->Light) : std::nullopt;
    }

    void FireParticles::Update(ObjectList objects, int tick, float now, const PlaceOf& place)
    {
        _smoke.clear();
        _fire.clear();
        _flames.clear();
        _haze.clear();

        // Burnt out, or begun later than now: a loaded game went back.
        std::erase_if(_bursts, [&](const Burst& burst) { return now - burst.Start > SmokeTicksMax || burst.Start > static_cast<float>(tick); });

        for (const auto& obj : objects)
        {
            if (obj->EffectFrames > 0 && !obj->Dead && obj->Visible && _bursts.size() < MostBursts && !HasBurst(obj))
            {
                Begin(obj, tick);
            }

            if (const auto light = ShotLight(*obj))
            {
                AddShot(*obj, *light, place(*obj));
            }
        }

        for (auto& burst : _bursts)
        {
            // Kurt falls on, and his fire with him.
            if (const auto owner = burst.Owner.lock(); owner != nullptr && !owner->Dead)
            {
                burst.Position = place(*owner);
            }

            Add(burst, Math::Max(now - burst.Start, 0.f));
        }
    }

    bool FireParticles::HasBurst(const std::shared_ptr<MdkObject>& obj) const
    {
        return std::any_of(_bursts.begin(), _bursts.end(), [&obj](const Burst& burst) { return burst.Owner.lock() == obj; });
    }

    void FireParticles::Begin(const std::shared_ptr<MdkObject>& obj, int tick)
    {
        // A saved game's numbers may be broken.
        if (!std::isfinite(obj->EffectTime + obj->Scale + obj->Position.LengthSquared()))
        {
            return;
        }

        Burst burst{obj, obj->Position, Math::Max(obj->Scale, 0.1f), static_cast<float>(tick) - obj->EffectTime, {}};
        burst.Motes.reserve(FlameCount + Puffs + Sparks);

        const auto way = [this]
        {
            const auto height = Between(-1.f, 1.f);
            const auto turn = Between(0.f, 2.f * MathF::PI);
            const auto level = MathF::Sqrt(1.f - height * height);
            return Vector3(level * MathF::Cos(turn), level * MathF::Sin(turn), height);
        };

        const auto turned = [this] { return Between(0.f, 2.f * MathF::PI); };
        for (int i = 0; i < FlameCount; i++)
        {
            burst.Motes.push_back({Kind::Flame, way(), Between(0.1f, 0.85f), Between(0.28f, 0.62f), Between(FireTicksMin, FireTicksMax), turned(), Between(1.f, 90.f)});
        }

        for (int i = 0; i < Puffs; i++)
        {
            burst.Motes.push_back({Kind::Puff, way(), Between(0.3f, 0.95f), Between(0.6f, 1.1f), Between(SmokeTicksMin, SmokeTicksMax), turned(), Between(1.f, 90.f)});
        }

        for (int i = 0; i < Sparks; i++)
        {
            burst.Motes.push_back({Kind::Spark, way(), Between(SparkSpeedMin, SparkSpeedMax), Between(0.6f, 1.4f), Between(SparkTicksMin, SparkTicksMax), 0.f, 0.f});
        }

        _bursts.push_back(std::move(burst));
    }

    void FireParticles::AddHaze(const Burst& burst, float age)
    {
        if (age >= HazeTicks)
        {
            return;
        }

        const auto gone = age / HazeTicks;
        const auto reach = Reach * burst.Scale;
        const auto strength = HazeStrength * Math::Min(age / HazeComes, 1.f) * (1.f - gone);
        Glow air{burst.Position + Vector3::UnitZ() * (reach * HazeRise * gone), reach * HazeSize, Vector4(0.f, 0.f, 0.f, strength),
            age / TicksPerSecond, burst.Motes.front().Seed};
        air.Flame = 1.f;
        _haze.push_back(air);
    }

    void FireParticles::Add(const Burst& burst, float age)
    {
        AddHaze(burst, age);
        if (age < FlashTicks)
        {
            const auto left = 1.f - age / FlashTicks;
            _fire.push_back(Glow{burst.Position, Reach * burst.Scale * (1.6f + age * 0.35f), Vector4(1.f, 0.72f, 0.38f, 1.f) * (left * left * 1.6f)});
        }

        for (const auto& mote : burst.Motes)
        {
            AddMote(burst, mote, age);
        }
    }

    void FireParticles::AddMote(const Burst& burst, const Mote& mote, float age)
    {
        const auto begins = mote.Is == Kind::Puff ? SmokeStart : 0.f;
        const auto gone = (age - begins) / (mote.Ticks - begins);
        if (gone < 0.f || gone >= 1.f)
        {
            return;
        }

        const auto reach = Reach * burst.Scale;
        if (mote.Is == Kind::Spark)
        {
            const auto speed = mote.Speed * MathF::Sqrt(burst.Scale);
            const auto velocity = mote.Way * speed - Vector3::UnitZ() * (SparkFall * age);
            const auto at = burst.Position + mote.Way * (speed * age) - Vector3::UnitZ() * (SparkFall * age * age * 0.5f);
            const auto light = Vector3::Lerp(Vector3(2.4f, 1.5f, 0.6f), Vector3(1.2f, 0.25f, 0.04f), gone) * (1.f - gone * gone);
            _fire.push_back(Glow{at, SparkWidth * mote.Size, Vector4(light, 1.f), 0.f, 0.f, velocity * SparkTrail});
            return;
        }

        // Thrown out fast, stopped by the air, then only rising.
        const auto thrown = 1.f - MathF::Exp(-Drag * age);
        const auto rise = (mote.Is == Kind::Puff ? SmokeRise : FireRise) * age * MathF::Sqrt(burst.Scale);
        const auto at = burst.Position + mote.Way * (reach * mote.Speed * thrown) + Vector3::UnitZ() * rise;
        if (mote.Is == Kind::Flame)
        {
            // The outer ones are cooler: a pale heart, a dark rim. Covers until its last third,
            // then breaks up.
            const auto size = reach * mote.Size * (0.6f + 0.75f * thrown);
            const auto spin = mote.Spin + age * 0.03f;
            const auto uneven = 0.45f + 1.3f * Chance(static_cast<int>(mote.Seed * 100.f));
            const auto light = FireLight(Math::Min(gone * 0.75f + mote.Speed * 0.45f, 1.f)) * uneven;
            _flames.push_back(Glow{at, size, Vector4(light * 1.6f, Math::Min((1.f - gone) * 3.f, 1.f)), spin, mote.Seed});
            _fire.push_back(Glow{at, size, Vector4(light * (0.45f * (1.f - gone) * (1.f - gone)), 1.f), spin, mote.Seed});
            return;
        }

        // Comes as the fire goes, then thins.
        const auto cover = 0.85f * Math::Min(gone * 6.f, 1.f) * Math::Min((1.f - gone) * 1.6f, 1.f);
        const auto grey = 0.012f + 0.03f * gone;
        _smoke.push_back(Glow{at, reach * mote.Size * (0.6f + 0.8f * gone), Vector4(grey, grey * 0.94f, grey * 0.88f, cover), mote.Spin + age * 0.012f, mote.Seed});
    }

    Vector3 FireParticles::FireLight(float gone)
    {
        const Vector3 hot(1.2f, 0.6f, 0.16f);
        const Vector3 orange(0.6f, 0.13f, 0.015f);
        const Vector3 ember(0.09f, 0.012f, 0.003f);
        constexpr float Turns = 0.35f;
        return gone < Turns ? Vector3::Lerp(hot, orange, gone / Turns) : Vector3::Lerp(orange, ember, (gone - Turns) / (1.f - Turns));
    }

    void FireParticles::AddShot(MdkObject& obj, Vector3 light, Vector3 at)
    {
        const auto [yawSin, yawCos] = MathF::SinCos(Scripts::ScriptMath::ToRadians(obj.Yaw));
        const auto [pitchSin, pitchCos] = MathF::SinCos(Scripts::ScriptMath::ToRadians(obj.Pitch));
        const auto way = Vector3(yawCos * pitchCos, yawSin * pitchCos, pitchSin);
        AddSpindle(at, HaloWidth, Vector4(light * HaloStrength, 1.f), way * HaloLength);
        if (!IsBolt(obj))
        {
            // The model shows; a pale light at its heart makes it burn.
            _fire.push_back(Glow{at, HeartSize, Vector4(light + Vector3(0.5f, 0.5f, 0.5f), 1.f)});
            return;
        }

        AddSpindle(at, CoreWidth, Vector4(light * CoreStrength, 1.f), way * CoreLength);
        AddSpindle(at + way * HeadAhead, HeadWidth, Vector4(5.f, 3.2f, 1.4f, 1.f), way * HeadLength);
    }

    void FireParticles::AddSpindle(Vector3 at, float width, Vector4 colour, Vector3 axis)
    {
        const auto half = axis * 0.5f;
        _fire.push_back(Glow{at - half * 0.5f, width, colour, 0.f, 0.f, half});
        _fire.push_back(Glow{at + half * 0.5f, width, colour, 0.f, 0.f, -half});
    }

    void FireParticles::AddFires(ObjectList boxes, float now)
    {
        int number = 0;
        for (const auto& box : boxes)
        {
            if (!IsFire(*box))
            {
                continue;
            }

            AddFire(*box, now);
            number++;
            if (number == MostFires)
            {
                return;
            }
        }
    }

    float FireParticles::Burning(const MdkObject& box)
    {
        const auto age = box.Variables.empty() ? 0.f : box.Variables[0];
        return Math::Clamp(BoxStart + age / BoxCatch, 0.f, 1.f) * Math::Clamp((BoxSeconds - age) / BoxDying, 0.f, 1.f);
    }

    void FireParticles::AddFire(const MdkObject& box, float now)
    {
        constexpr int Rolls = 8;
        constexpr int Cycles = 64;
        // Its own flames by its number, not its place in the list: that changes when another goes out.
        constexpr int Numbers = 4096;
        const auto number = Math::Max(box.InstanceId, 0) % Numbers;
        const auto whole = Scripts::ScriptMath::Size(box.Model->Bounds);
        const auto size = whole * Burning(box);
        const auto width = Math::Max(size.X, size.Y);

        // A saved game's box may be any size.
        if (!(width > 0.f && size.Z > 0.f && std::isfinite(width + size.Z + box.Position.LengthSquared())))
        {
            return;
        }

        const auto foot = box.Position - Vector3::UnitZ() * (whole.Z * 0.5f);

        // The tongues, narrower and lower to the sides.
        for (int i = 0; i < BoxSheets; i++)
        {
            // Small: the shader's noise multiplies it, and a large one turns the flames to blocks.
            const auto own = 1.f + Chance(number * BoxSheets + i) * 90.f;
            const auto side = static_cast<float>(i) - (BoxSheets - 1) * 0.5f;
            const auto tall = size.Z * (1.5f - 0.35f * MathF::Abs(side));
            const auto wide = width * 0.75f;
            const auto at = foot + Vector3(side * width * 0.18f, -side * width * 0.18f, tall * 0.5f);
            Glow sheet{at, wide, Vector4(_upright, _upright, _upright, 1.f), now / TicksPerSecond + own, own};
            sheet.Flame = tall / wide;
            _fire.push_back(sheet);
        }

        Glow air{foot + Vector3::UnitZ() * (size.Z * BoxHazeUp), width * BoxHazeWidth, Vector4(0.f, 0.f, 0.f, BoxHazeStrength),
            now / TicksPerSecond, 1.f + Chance(number) * 90.f};
        air.Flame = size.Z * BoxHazeTall / air.Size;
        _haze.push_back(air);

        // Each flame begins again and again, elsewhere on the foot each time.
        for (int i = 0; i < BoxFlames + BoxPuffs; i++)
        {
            const auto isPuff = i >= BoxFlames;
            const auto own = (number * (BoxFlames + BoxPuffs) + i) * Cycles * Rolls;
            const auto ticks = isPuff ? BoxPuffTicks : BoxFlameTicksMin + (BoxFlameTicksMax - BoxFlameTicksMin) * Chance(own);
            const auto turns = now / ticks + Chance(own + 1);
            const auto gone = turns - MathF::Floor(turns);
            const auto seed = own + static_cast<int>(MathF::Floor(turns)) % Cycles * Rolls;

            const auto angle = Chance(seed + 2) * 2.f * MathF::PI;
            const auto out = MathF::Sqrt(Chance(seed + 3)) * width * 0.32f;
            const auto aside = Vector3(MathF::Cos(angle), MathF::Sin(angle), 0.f) * out;
            const auto spin = Chance(seed + 4) * 2.f * MathF::PI + gone;
            const auto lumps = 1.f + Chance(seed + 5) * 90.f;
            if (isPuff)
            {
                const auto at = foot + aside + Vector3::UnitZ() * (size.Z * (0.6f + gone * 0.9f));
                const auto cover = 0.22f * Math::Min(gone * 4.f, 1.f) * (1.f - gone);
                _smoke.push_back(Glow{at, width * (0.5f + 0.6f * gone), Vector4(0.03f, 0.028f, 0.026f, cover), spin, lumps});
                continue;
            }

            // Wide at the foot, drawn in to the middle as it rises; the outer ones stay low.
            const auto height = size.Z * (0.95f - 0.45f * out / (width * 0.32f));
            const auto at = foot + aside * (1.f - gone * 0.7f) + Vector3::UnitZ() * (size.Z * 0.12f + height * gone);
            const auto light = FireLight(gone);
            const auto comes = Math::Min(gone * 6.f, 1.f);
            const auto wide = width * (0.7f - 0.45f * gone);
            _flames.push_back(Glow{at, wide, Vector4(light * 0.8f, 0.7f * comes * Math::Min((1.f - gone) * 2.f, 1.f)), spin, lumps});
            _fire.push_back(Glow{at, wide, Vector4(light * (0.15f * comes * (1.f - gone)), 1.f), spin, lumps});
        }
    }

    void FireParticles::AddTrails(EffectList effects, float alpha)
    {
        for (const auto& effect : effects)
        {
            // A spark is its own streak: puffs behind it were a string of beads.
            if (effect->Kind != Scripts::Effects::Kind::Trail || effect->Source == Scripts::Effects::Source::Spark)
            {
                continue;
            }

            const auto gone = Math::Clamp(1.f - (effect->Life + 1.f - alpha) / Scripts::Effects::TrailLife, 0.f, 1.f);
            const auto at = effect->PositionAt(alpha);
            const auto size = TrailNew + (TrailOld - TrailNew) * gone;
            const auto seed = 1.f + Chance(static_cast<int>(at.X * 10.f)) * 90.f;
            _smoke.push_back(Glow{at, size, Vector4(0.05f, 0.046f, 0.042f, 0.4f * Math::Min(gone * 3.f, 1.f) * (1.f - gone)), seed, seed});
            const auto heat = 1.f - gone * 1.6f;
            if (heat > 0.f)
            {
                _fire.push_back(Glow{at, size, Vector4(FireLight(gone) * (heat * 1.4f), 1.f), seed, seed});
            }
        }
    }

    void FireParticles::AddMuzzle(Vector3 at, Vector3 way, int frame)
    {
        constexpr int Rolls = 4;
        const auto right = Vector3::Normalize(Vector3::Cross(way, Vector3::UnitZ()));
        const auto up = Vector3::Cross(right, way);
        _fire.push_back(Glow{at + way * 0.3f, MuzzleHalo, Vector4(0.3f, 0.13f, 0.03f, 1.f)});
        _fire.push_back(Glow{at + way * 0.2f, MuzzleCore, Vector4(4.f, 2.8f, 1.3f, 1.f)});

        // The long flame ahead, the short ones round it: a star that turns with each shot. Each
        // is a streak whose bright head is at the gun.
        const auto spike = [&](Vector3 axis) { _fire.push_back(Glow{at + axis * 0.5f, MuzzleWidth, Vector4(2.6f, 1.3f, 0.35f, 1.f), 0.f, 0.f, -axis}); };
        spike(way * (MuzzleLength * (0.7f + 0.5f * Chance(frame * Rolls))));
        for (int i = 0; i < MuzzleSpikes; i++)
        {
            const auto turn = (static_cast<float>(i) + Chance(frame * Rolls + 1)) * 2.f * MathF::PI / MuzzleSpikes;
            const auto length = MuzzleSide * (0.6f + 0.8f * Chance((frame * MuzzleSpikes + i) * Rolls + 2));
            spike((right * MathF::Cos(turn) + up * MathF::Sin(turn) + way * 0.6f) * length);
        }
    }
}
