#include <string>

#include <doctest.h>

#include "core/DotNet.h"
#include "game/RideTest.h"

using Mdk::FormatException;
using Mdk::Vector3;
using Mdk::Game::TeleportTarget;

TEST_CASE("TeleportTargetTests.TakesAPlaceAndAYaw")
{
    const auto place = TeleportTarget::Parse("MEAT_5,1,2,3");
    CHECK("MEAT_5" == place.Arena);
    CHECK(Vector3(1, 2, 3) == place.Position);
    CHECK(90.f == place.Yaw);

    CHECK(270.f == TeleportTarget::Parse("MEAT_5,1,2,3,270").Yaw);
}

TEST_CASE("TeleportTargetTests.RejectsOtherText")
{
    for (const auto* text : {"MEAT_5", "MEAT_5,1,2", "MEAT_5,1,2,3,4,5", "MEAT_5,1,2,3,NaN", "MEAT_5,Infinity,2,3"})
    {
        CAPTURE(text);
        CHECK_THROWS_AS(TeleportTarget::Parse(text), FormatException);
    }
}
