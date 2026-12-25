#include <doctest.h>

#include <cstdlib>
#include <vector>

#include "core/DotNet.h"
#include "game/level/ReliefMap.h"

using namespace Mdk;
using namespace Mdk::Game::Level;

// The relief guessed from a texture's colours.

namespace
{
    constexpr int Side = 16;
    constexpr int Scale = 2;
    // 128 and 255 as sRGB bytes: a flat texel.
    constexpr int Flat = 188;
    constexpr int Out = 255;

    // A grey picture, brighter from column bright on.
    std::vector<byte> Picture(int bright)
    {
        std::vector<byte> rgba;
        for (int i = 0; i < Side * Side; i++)
        {
            const auto grey = static_cast<byte>(i % Side >= bright ? 200 : 50);
            rgba.insert(rgba.end(), {grey, grey, grey, 255});
        }

        return rgba;
    }
}

TEST_CASE("ReliefMapTests.EvenPictureIsFlat")
{
    const auto relief = ReliefMap::Of(Picture(0), Side, Side, Scale);

    REQUIRE(relief.size() == Side * Side * 4);
    for (size_t i = 0; i < relief.size(); i += 4)
    {
        CHECK(relief[i] == Flat);
        CHECK(relief[i + 1] == Flat);
        CHECK(relief[i + 2] == Out);
        CHECK(relief[i + 3] == ReliefMap::Roughness);
    }
}

TEST_CASE("ReliefMapTests.LampsStayFlat")
{
    // A yellow lamp with a white heart in a dark wall: its painted shine is light, not a slope.
    constexpr int Wide = 48;
    constexpr int Middle = Wide / 2;
    std::vector<byte> rgba;
    for (int i = 0; i < Wide * Wide; i++)
    {
        const auto off = std::abs(i % Wide - Middle);
        const auto shade = off < 3 ? std::vector<byte>{250, 250, 235, 255} : off < 14 ? std::vector<byte>{205, 210, 10, 255} : std::vector<byte>{40, 38, 35, 255};
        rgba.insert(rgba.end(), shade.begin(), shade.end());
    }

    const auto relief = ReliefMap::Of(rgba, Wide, Wide, Scale);
    for (int x = Middle - 8; x <= Middle + 8; x++)
    {
        CHECK(std::abs(relief[x * 4] - Flat) <= 4);
    }
}

TEST_CASE("ReliefMapTests.SlopesFaceTheDarkSide")
{
    const auto relief = ReliefMap::Of(Picture(Side / 2), Side, Side, Scale);

    // Up from dark to bright in the middle: facing left; down again over the tile's edge: right.
    CHECK(relief[(Side / 2) * 4] < Flat);
    CHECK(relief[0] > Flat);
    CHECK(relief[(Side / 2) * 4 + 1] == Flat);
}
