#include <chrono>
#include <limits>
#include <optional>
#include <vector>

#include <doctest.h>

#include "core/Numerics.h"
#include "game/kurt/KurtShadow.h"

using namespace Mdk;
using namespace Mdk::Game::Kurt;
using Mdk::Engine::Render::Vertex;

namespace
{
    constexpr int CellCorners = 6;
    constexpr int AllCorners = KurtShadow::Cells * KurtShadow::Cells * CellCorners;
}

TEST_CASE("KurtShadowTests.LiesOnTheFloorUnderEachCorner")
{
    std::vector<Vertex> vertices;
    const auto slope = [](Vector3 p) { return std::optional(p.X * 0.5f); };

    KurtShadow::Lay(Vector3(10.f, 0.f, 5.f), 2.f, slope, vertices);

    REQUIRE(vertices.size() == AllCorners);
    for (const auto& v : vertices)
    {
        CHECK(v.Position.Z == doctest::Approx(v.Position.X * 0.5f).epsilon(0.05));
        CHECK(v.Position.Z > v.Position.X * 0.5f);
    }
}

TEST_CASE("KurtShadowTests.EndsAtALedgeAndWhereNoFloorIs")
{
    std::vector<Vertex> vertices;
    const auto ledge = [](Vector3 p) { return std::optional(p.X > 0.1f ? -20.f : 0.f); };
    KurtShadow::Lay(Vector3::Zero(), 2.f, ledge, vertices);

    // The cells over the edge are gone, those on either floor stay.
    CHECK(vertices.size() == AllCorners - KurtShadow::Cells * CellCorners);

    KurtShadow::Lay(Vector3::Zero(), 2.f, [](Vector3) { return std::optional<float>(); }, vertices);
    CHECK(vertices.empty());
}

TEST_CASE("KurtShadowTests.FadesWithHeight")
{
    CHECK(KurtShadow::Darkness(0.f) > KurtShadow::Darkness(5.f));
    CHECK(KurtShadow::Darkness(KurtShadow::FadeHeight) == 0.f);
    CHECK(KurtShadow::Darkness(-1.f) == KurtShadow::Darkness(0.f));
}

// A spot was hard to see on most floors: the body's own outline, along the light, from the feet on.
TEST_CASE("KurtShadowTests.CastsTheBodysOutline")
{
    // A pole of height 2 and width 0.4, light going down and to +X.
    const Vector3 feet(10.f, 5.f, 3.f);
    const Vector3 side(0.f, 0.2f, 0.f);
    const Vector3 up(0.f, 0.f, 2.f);
    const std::vector pole{feet - side, feet + side, feet + side + up, feet - side, feet + side + up, feet - side + up};
    std::vector<byte> cover;

    const auto patch = KurtShadow::Cast(pole, feet, Vector3(1.f, 0.f, -1.f), cover);

    REQUIRE(cover.size() == KurtShadow::ImageSide * KurtShadow::ImageSide);
    const auto at = [&](float x, float y)
    {
        const auto texel = [&](float a, float middle) { return static_cast<int>(((a - middle) / patch.Radius + 1.f) * KurtShadow::ImageSide / 2.f); };
        return static_cast<int>(cover[texel(y, patch.Middle.Y) * KurtShadow::ImageSide + texel(x, patch.Middle.X)]);
    };

    CHECK(patch.Middle.X == doctest::Approx(11.f));
    CHECK(at(10.2f, 5.f) == 255);
    CHECK(at(11.8f, 5.f) == 255);
    CHECK(at(11.f, 5.6f) == 0);
    CHECK(at(9.95f, 5.f) < 255);
}

TEST_CASE("KurtShadowTests.NothingCastsNothing")
{
    std::vector<byte> cover;
    const Vector3 down(0.f, 0.f, -1.f);
    CHECK(KurtShadow::Cast({}, Vector3::Zero(), down, cover).Radius == 0.f);

    // A broken mod's: one point, and corners no number holds the distance of.
    const std::vector point(3, Vector3(1.f, 2.f, 3.f));
    CHECK(KurtShadow::Cast(point, Vector3::Zero(), down, cover).Radius == 0.f);
    constexpr float Huge = std::numeric_limits<float>::max();
    const std::vector huge{Vector3(-Huge, 0.f, 0.f), Vector3(Huge, 0.f, 0.f), Vector3(0.f, Huge, 0.f)};
    CHECK(KurtShadow::Cast(huge, Vector3::Zero(), down, cover).Radius == 0.f);
}

// A mod's stack of large triangles doesn't hold the frame up.
TEST_CASE("KurtShadowTests.StopsAtItsTexels")
{
    const Vector3 a(-2.f, -2.f, 0.f);
    const Vector3 b(2.f, -2.f, 0.f);
    const Vector3 c(0.f, 2.f, 0.f);
    std::vector<Vector3> stack;
    for (auto i = 0; i < 200000; i++)
    {
        stack.insert(stack.end(), {a, b, c});
    }

    std::vector<byte> cover;
    const auto start = std::chrono::steady_clock::now();
    CHECK(KurtShadow::Cast(stack, Vector3::Zero(), Vector3(0.f, 0.f, -1.f), cover).Radius > 0.f);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(200));
    CHECK(cover[KurtShadow::ImageSide * KurtShadow::ImageSide / 2 + KurtShadow::ImageSide / 2] == 255);
}
