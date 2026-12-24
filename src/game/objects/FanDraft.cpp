#include "game/objects/FanDraft.h"

namespace Mdk::Game::Objects
{
    using Engine::Render::Glow;
    using Scripts::Fans;

    void FanDraft::Begin(float now)
    {
        _now = MathF::Max(now, 0.f);
        _motes.clear();
        _lights.clear();
    }

    int FanDraft::CountOf(const Fans::Column& column)
    {
        const auto size = column.End - column.Start;
        const auto count = Math::Clamp(size.X * size.Y / AreaPerMote, static_cast<float>(MotesMin), static_cast<float>(MotesMax));
        return static_cast<int>(count);
    }

    float FanDraft::Chance(uint mote, uint way, uint use)
    {
        // Integer mixing (MurmurHash3's last steps) of the three numbers.
        auto h = mote * 0x9e3779b1u ^ way * 0x85ebca6bu ^ use * 0xc2b2ae35u;
        h = (h ^ (h >> 16)) * 0x85ebca6bu;
        h = (h ^ (h >> 13)) * 0xc2b2ae35u;
        h ^= h >> 16;
        return static_cast<float>(h >> 8) / static_cast<float>(1u << 24);
    }

    void FanDraft::Add(const Fans::Column& column)
    {
        enum Use : uint { Phase, Pace, AcrossX, AcrossY, Swing };

        const auto size = column.End - column.Start;
        const auto reach = MathF::Min(size.Z, ReachMax);
        if (!(reach >= ReachMin))
        {
            return;
        }

        const auto speed = Math::Clamp(column.Speed, SpeedMin, SpeedMax);
        const auto count = static_cast<uint>(CountOf(column));
        for (uint i = 0; i < count; i++)
        {
            // Up the box again and again, each time elsewhere on the grate.
            const auto pace = speed * (0.7f + 0.6f * Chance(i, 0, Pace));
            const auto turns = _now / TicksPerSecond * pace / reach + Chance(i, 0, Phase);
            const auto way = static_cast<uint>(turns);
            const auto risen = turns - MathF::Floor(turns);

            const auto swing = (risen * SwayTurns + Chance(i, way, Swing)) * 2.f * MathF::PI;
            const Vector3 at(
                column.Start.X + size.X * Chance(i, way, AcrossX) + MathF::Sin(swing) * Sway * risen,
                column.Start.Y + size.Y * Chance(i, way, AcrossY) + MathF::Cos(swing) * Sway * risen,
                column.Start.Z + reach * risen);

            const auto shown = MathF::Min(risen * 12.f, 1.f) * (1.f - risen * risen);
            // Along its way, the swing too: straight up they'd look like rain.
            const auto turning = SwayTurns * 2.f * MathF::PI * Sway * risen / reach;
            const auto axis = Vector3(MathF::Cos(swing) * turning, -MathF::Sin(swing) * turning, 1.f) * (pace * Trail);
            if (i % EmberEvery != 0)
            {
                _motes.push_back(Glow{at, DustWidth, Vector4(0.62f, 0.6f, 0.55f, 0.6f * shown), 0.f, 0.f, axis});
                continue;
            }

            _motes.push_back(Glow{at, EmberWidth, Vector4(1.f, 0.3f, 0.04f, 0.9f * shown), 0.f, 0.f, axis});
            _lights.push_back(Glow{at, EmberWidth * 1.6f, Vector4(Vector3(1.6f, 0.6f, 0.12f) * shown, 1.f), 0.f, 0.f, axis});
        }
    }
}
