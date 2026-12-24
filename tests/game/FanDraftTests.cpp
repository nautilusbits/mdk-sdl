#include <doctest.h>

#include "game/objects/FanDraft.h"

using namespace Mdk;
using Mdk::Game::Objects::FanDraft;
using Mdk::Game::Scripts::Fans;

namespace
{
    // Level 6's TUBEFAN, 23 x 28 units.
    const Fans::Column Tube{Vector3(-1879.f, -96.f, -1083.5f), Vector3(-1856.f, -68.f, -606.f), 106.f};
    constexpr float Aside = 1.f;
}

TEST_CASE("FanDraftTests.TheMotesRiseInTheirBox")
{
    FanDraft draft;
    for (float now = 0.f; now < 300.f; now += 7.3f)
    {
        draft.Begin(now);
        draft.Add(Tube);
        CHECK(static_cast<int>(draft.Motes().size()) == FanDraft::CountOf(Tube));
        CHECK_FALSE(draft.Lights().empty());
        for (const auto& mote : draft.Motes())
        {
            CHECK(mote.Position.X > Tube.Start.X - Aside);
            CHECK(mote.Position.X < Tube.End.X + Aside);
            CHECK(mote.Position.Y > Tube.Start.Y - Aside);
            CHECK(mote.Position.Y < Tube.End.Y + Aside);
            CHECK(mote.Position.Z >= Tube.Start.Z);
            CHECK(mote.Position.Z <= Tube.End.Z);
            CHECK(mote.Axis.Z > 0.f);
        }
    }
}

// Paused, nothing moves.
TEST_CASE("FanDraftTests.TheSameTimeIsTheSamePicture")
{
    FanDraft draft;
    draft.Begin(100.f);
    draft.Add(Tube);
    const auto first = draft.Motes()[0].Position;

    draft.Begin(100.f);
    draft.Add(Tube);
    CHECK(draft.Motes()[0].Position == first);

    draft.Begin(101.f);
    draft.Add(Tube);
    CHECK(draft.Motes()[0].Position.Z != first.Z);
}

TEST_CASE("FanDraftTests.AFlatBoxHasNoAir")
{
    FanDraft draft;
    draft.Begin(1.f);
    draft.Add(Fans::Column{Vector3::Zero(), Vector3(10.f, 10.f, 0.f), 20.f});
    CHECK(draft.Motes().empty());
}
