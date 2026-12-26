#pragma once

#include <functional>
#include <optional>

#include "core/Numerics.h"
#include "engine/audio/SpatialMixer.h"

namespace Mdk::Game::Audio
{
    // The echo of the place Kurt is in, measured: the levels never said how big their rooms are.
    //
    //        ╲ │ ╱      from his head a few looks every way but down: how far the walls are, and how many
    //       ── ● ──     looks meet none (the open sky)
    //        ╱ │ ╲
    //   far walls ─► a long, late echo │ near ─► a short one │ open ─► hardly any
    class RoomEcho
    {
    public:
        // The first wall from a point to another, or null.
        using Look = std::function<std::optional<Vector3>(Vector3 from, Vector3 to)>;

        // Seconds passed with his head here; looks around now and then.
        void Listen(Vector3 head, float delta, const Look& look);

        const Engine::Audio::RoomSound& Room() const { return _room; }

        // The room of walls this far on average (units), with this share of looks into the open (0-1).
        static Engine::Audio::RoomSound Of(float walls, float open);

    private:
        static constexpr float Interval = 0.25f;
        // Walls further than this (units) don't answer.
        static constexpr float Reach = 400.f;

        Engine::Audio::RoomSound _room;
        float _wait = 0.f;
    };
}
