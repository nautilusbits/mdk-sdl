#include <doctest.h>

#include "game/level/TriangleGroups.h"

#include <limits>
#include <memory>

#include <json.hpp>

#include "formats/Arena.h"

using namespace Mdk;
using namespace Mdk::Game::Level;

namespace
{
    constexpr const char* ArenaName = "HMO_1";
    constexpr int Number = 1;
    constexpr int GroupShift = 24;

    // One triangle, in group 1, of two materials.
    std::shared_ptr<TriangleGroups> Groups()
    {
        auto arena = std::make_shared<Formats::Arena>();
        arena->Name = ArenaName;
        arena->Materials = {"A", "B"};
        arena->TriangleMaterials = {0};
        arena->TriangleFlags = {static_cast<uint>(Number) << GroupShift};
        auto groups = std::make_shared<TriangleGroups>();
        groups->Add(arena);
        return groups;
    }

    nlohmann::json Saved(int material) { return {{ArenaName, {{"1", {0, material}}}}}; }
}

TEST_CASE("TriangleGroupsTests.RestoresMaterials")
{
    const auto groups = Groups();
    for (const auto material : {1, -5})
    {
        groups->Restore(Saved(material));
        CHECK(groups->Get(ArenaName, Number)->Material == material);
    }
}

// A crafted save's material would index far outside the arena's names or the palette.
TEST_CASE("TriangleGroupsTests.RefusesUnknownMaterials")
{
    const auto groups = Groups();
    for (const auto material : {2, 1000000000, -1000000000, std::numeric_limits<int>::min()})
    {
        CAPTURE(material);
        CHECK_THROWS(groups->Restore(Saved(material)));
    }
}

// Scripts repeat themselves each tick: only a change is told.
TEST_CASE("TriangleGroupsTests.TellsOnlyChanges")
{
    const auto groups = Groups();
    int told = 0;
    groups->Changed = [&told](const std::string&, int) { told++; };

    groups->SetMaterial(ArenaName, Number, 1);
    groups->SetMaterial(ArenaName, Number, 1);

    CHECK(told == 1);
}
