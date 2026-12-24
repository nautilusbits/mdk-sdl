#include <bit>
#include <limits>
#include <string>
#include <vector>

#include <doctest.h>

#include "core/Numerics.h"
#include "formats/MdkData.h"
#include "game/level/DoorwayPlane.h"
#include "game/level/LevelData.h"
#include "shared/GameData.h"

using namespace Mdk;
using Mdk::Engine::Render::Primitive;
using Mdk::Engine::Render::Vertex;
using Mdk::Formats::Dti;
using Mdk::Game::Level::DoorwayPlane;
using Mdk::Game::Level::LevelData;
using Mdk::Tests::GameData;

namespace
{
    // Out along +Y at y = 10.
    constexpr DoorwayPlane Doorway{1, 1.0f, 10.0f};

    std::vector<Vertex> Shape(std::initializer_list<Vector3> points)
    {
        std::vector<Vertex> vertices;
        for (const auto& p : points)
        {
            vertices.emplace_back(p, Vector2(p.X, p.Y));
        }

        return vertices;
    }

    Dti::Record Connection(int id, int direction, Vector3 at)
    {
        return Dti::Record{LevelData::Connection, id, std::bit_cast<float>(direction), at, at, ""};
    }

    // Two arenas joined by connection 1000 with these directions.
    Dti Pair(int out, int back)
    {
        Dti dti;
        dti.Arenas = {{"A", 0, {Connection(1000, out, Vector3(1, 2, 3))}}, {"B", 0, {Connection(1000, back, Vector3(1, 2, 3))}}};
        return dti;
    }
}

TEST_CASE("DoorwayPlaneTests.SidesStayWhole")
{
    const auto past = Doorway.Split(Shape({{0, 11, 0}, {5, 12, 0}, {0, 20, 0}}), Primitive::Triangles);
    CHECK(past.Before.empty());
    CHECK(3 == past.Past.size());

    const auto before = Doorway.Split(Shape({{0, 1, 0}, {5, 2, 0}, {0, 9, 0}}), Primitive::Triangles);
    CHECK(3 == before.Before.size());
    CHECK(before.Past.empty());
}

// The wall around a doorway lies in its plane: before it.
TEST_CASE("DoorwayPlaneTests.TheDoorwaysWallIsBefore")
{
    const auto wall = Doorway.Split(Shape({{0, 10, 0}, {5, 10, 0}, {0, 10.01f, 5}}), Primitive::Triangles);
    CHECK(3 == wall.Before.size());
    CHECK(wall.Past.empty());
}

TEST_CASE("DoorwayPlaneTests.ADoorInThePlaneIsBefore")
{
    CHECK(!Doorway.IsPast(Vector3(0, 9, 0)));
    CHECK(!Doorway.IsPast(Vector3(0, 10.01f, 0)));
    CHECK(Doorway.IsPast(Vector3(0, 11, 0)));
}

TEST_CASE("DoorwayPlaneTests.SplitsAcross")
{
    // Two corners before: a triangle past, a quad (two triangles) before.
    const auto split = Doorway.Split(Shape({{0, 20, 0}, {-10, 0, 0}, {10, 0, 0}}), Primitive::Triangles);
    REQUIRE(3 == split.Past.size());
    REQUIRE(6 == split.Before.size());
    for (const auto* half : {&split.Past, &split.Before})
    {
        // Wound as before, the texture at the place it had.
        const auto& v = *half;
        for (size_t i = 0; i < v.size(); i += 3)
        {
            const auto normal = Vector3::Cross(v[i + 1].Position - v[i].Position, v[i + 2].Position - v[i].Position);
            CHECK(normal.Z > 0.0f);
        }

        for (const auto& corner : v)
        {
            CHECK(corner.Uv.X == doctest::Approx(corner.Position.X));
            CHECK(corner.Uv.Y == doctest::Approx(corner.Position.Y));
        }
    }

    for (const auto& corner : split.Past)
    {
        CHECK(corner.Position.Y >= 10.0f);
    }

    const auto line = Doorway.Split(Shape({{0, 0, 0}, {0, 20, 0}}), Primitive::Lines);
    REQUIRE(2 == line.Past.size());
    REQUIRE(2 == line.Before.size());
    CHECK(line.Past[0].Position.Y == doctest::Approx(10.0f));
}

// A broken mod's corner: nothing may get lost, the batches after it count on it.
TEST_CASE("DoorwayPlaneTests.KeepsABrokenTriangle")
{
    constexpr float Broken = std::numeric_limits<float>::quiet_NaN();
    const auto split = Doorway.Split(Shape({{0, 0, 0}, {0, 20, 0}, {5, Broken, 0}}), Primitive::Triangles);
    CHECK(3 == split.Before.size());
    CHECK(split.Past.empty());
}

TEST_CASE("DoorwayPlaneTests.NeedsOppositeEnds")
{
    const auto cut = DoorwayPlane::Between(Pair(0, 1), "A", "B");
    REQUIRE(cut.has_value());
    CHECK(0 == cut->Axis);
    CHECK(cut->Past(Vector3(0, 0, 0)) > 0.0f);

    // The 1996 demo's connections have no direction; other arenas no connection.
    CHECK(!DoorwayPlane::Between(Pair(0, 0), "A", "B").has_value());
    CHECK(!DoorwayPlane::Between(Pair(0, 1), "A", "A").has_value());
    CHECK(!DoorwayPlane::Between(Pair(0, 1), "A", "C").has_value());
}

// The levels' doorways are planes, the same from both arenas.
DATA_TEST_CASE("DoorwayPlaneTests.EveryDoorwayIsAPlane")
{
    constexpr int FirstLevel = 3;
    constexpr int LastLevel = 8;
    for (int number = FirstLevel; number <= LastLevel; number++)
    {
        const LevelData level(*GameData::Data(), number);
        for (const auto& near : level.Dti->Arenas)
        {
            for (const auto& far : level.Dti->Arenas)
            {
                const auto shared = [&near, &far]
                {
                    for (const auto& a : near.Records)
                    {
                        for (const auto& b : far.Records)
                        {
                            if (a.Type == LevelData::Connection && b.Type == LevelData::Connection && a.Id == b.Id)
                            {
                                return true;
                            }
                        }
                    }

                    return false;
                };
                CHECK_MESSAGE(DoorwayPlane::Between(*level.Dti, near.Name, far.Name).has_value() == (&near != &far && shared()), near.Name, " ", far.Name);
            }
        }
    }
}

// LEVEL6: falling out of OLYM_4's window over COLYM_4's open bottom, only the sky's white showed below.
TEST_CASE("DoorwayPlaneTests.FindsTheArenaBelowAHatch")
{
    constexpr int down = 6;
    constexpr int up = 7;
    auto dti = Pair(down, up);
    auto& hatch = dti.Arenas[0].Records[0];
    hatch.Position = Vector3(0.f, 0.f, 10.f);
    hatch.BoxEnd = Vector3(4.f, 4.f, 10.f);
    dti.Arenas[1].Records[0].Position = hatch.Position;
    const auto& from = dti.Arenas[0].Name;

    CHECK(DoorwayPlane::ArenaBelow(dti, from, Vector3(2.f, 2.f, 30.f)) == dti.Arenas[1].Name);
    CHECK(DoorwayPlane::ArenaBelow(dti, from, Vector3(5.f, 2.f, 30.f)).empty());
    CHECK(DoorwayPlane::ArenaBelow(dti, from, Vector3(2.f, 2.f, 5.f)).empty());
    CHECK(DoorwayPlane::ArenaBelow(dti, dti.Arenas[1].Name, Vector3(2.f, 2.f, 30.f)).empty());
}
