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
    CHECK(KurtShadow::Radius(10.f) > KurtShadow::Radius(0.f));
}
