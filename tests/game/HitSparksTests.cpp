#include <doctest.h>

#include "game/objects/HitSparks.h"

using namespace Mdk;
using Mdk::Game::Objects::HitSparks;

namespace
{
    constexpr int GreenSlime = 3;
    constexpr int Metal = 0x25;

    HitSparks::Piece Spark(int colour, int ticks)
    {
        HitSparks::Piece piece;
        piece.ColourBase = colour;
        piece.Ticks = ticks;
        piece.Center = Vector3(5.f, 6.f, 7.f);
        piece.Velocity = Vector3(0.5f, 0.f, 0.f);
        return piece;
    }

    size_t Lights(HitSparks& sparks, const HitSparks::Piece& piece, float now)
    {
        sparks.Begin(now);
        sparks.Add(piece, Vector3(0.f, 1.f, 0.f), 1.f);
        sparks.End();
        return sparks.Lights().size();
    }
}

TEST_CASE("HitSparksTests.OnlySlimeLeavesDrops")
{
    HitSparks sparks;
    CHECK(Lights(sparks, Spark(Metal, 60), 0.f) > 0);
    CHECK(sparks.Drops().empty());

    Lights(sparks, Spark(GreenSlime, 60), 1.f);
    CHECK_FALSE(sparks.Drops().empty());
}

TEST_CASE("HitSparksTests.ABurstIsShortAndTheEmberDies")
{
    HitSparks sparks;
    auto piece = Spark(Metal, 60);
    const auto first = Lights(sparks, piece, 0.f);

    piece.Ticks = 40;
    CHECK(Lights(sparks, piece, 20.f) == 1);
    CHECK(first > 1);

    piece.Ticks = 10;
    CHECK(Lights(sparks, piece, 50.f) == 0);
}

// Plain round drops looked like glass beads: all are streaks, or a mist with lumps.
TEST_CASE("HitSparksTests.SlimeIsNeverABead")
{
    HitSparks sparks;
    auto still = Spark(GreenSlime, 60);
    still.Velocity = Vector3::Zero();
    Lights(sparks, still, 0.f);
    for (const auto& drop : sparks.Drops())
    {
        CHECK((drop.Axis.Length() > drop.Size || drop.Seed != 0.f));
    }
}

// The game keeps its pieces and uses them again.
TEST_CASE("HitSparksTests.AReusedPieceBurstsAgain")
{
    HitSparks sparks;
    auto piece = Spark(Metal, 60);
    const auto first = Lights(sparks, piece, 0.f);
    piece.Ticks = 2;
    Lights(sparks, piece, 58.f);

    piece.Ticks = 70;
    CHECK(Lights(sparks, piece, 59.f) == first);
}
