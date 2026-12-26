#include "game/audio/RoomEcho.h"

#include <algorithm>

namespace Mdk::Game::Audio
{
    namespace
    {
        // Kurt is 4.3 units tall, 1.8 m.
        constexpr float Metres = 0.42f;
        constexpr float SpeedOfSound = 343.f;

        // A corridor's walls (2 m) ring for half a second, a hall's (40 m) for two and a half.
        constexpr float ShortDecay = 0.4f;
        constexpr float DecayPerMetre = 0.055f;
        constexpr float LongDecay = 3.f;

        // Loud enough to feel the room, not to drown the sounds.
        constexpr float FullLevel = 0.35f;
        constexpr float LongestDelay = 0.08f;

        // Every way the corners, edges and faces of a cube are, but down: the floor is always near.
        constexpr int Ways = 17;
    }

    Engine::Audio::RoomSound RoomEcho::Of(float walls, float open)
    {
        const auto metres = walls * Metres;
        const auto closed = 1.f - open;
        return {
            .Decay = std::min(ShortDecay + DecayPerMetre * metres, LongDecay),
            .Level = FullLevel * closed * closed,
            .Delay = std::min(metres / SpeedOfSound, LongestDelay),
        };
    }

    void RoomEcho::Listen(Vector3 head, float delta, const Look& look)
    {
        _wait -= delta;
        if (_wait > 0.f)
        {
            return;
        }

        _wait = Interval;
        auto walls = 0.f;
        auto met = 0;
        for (int x = -1; x <= 1; x++)
        {
            for (int y = -1; y <= 1; y++)
            {
                for (int z = 0; z <= 1; z++)
                {
                    const Vector3 way(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z));
                    if (way == Vector3::Zero())
                    {
                        continue;
                    }

                    if (const auto wall = look(head, head + Vector3::Normalize(way) * Reach))
                    {
                        walls += Vector3::Distance(head, *wall);
                        met++;
                    }
                }
            }
        }

        _room = Of(met > 0 ? walls / static_cast<float>(met) : 0.f, 1.f - static_cast<float>(met) / Ways);
    }
}
