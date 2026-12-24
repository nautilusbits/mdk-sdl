#include <doctest.h>

#include "game/menu/MenuCursor.h"

using namespace Mdk;
using Mdk::Game::Menu::MenuCursor;

// A mod's picture of the mouse cursor.
TEST_CASE("MenuCursorTests.APictureIsFittedToTheOriginalsSize")
{
    // 4 x 2 premultiplied: left half opaque red, right half red at half cover.
    Formats::Png::Image picture{4, 2, {}};
    for (auto y = 0; y < 2; y++)
    {
        picture.Rgba.insert(picture.Rgba.end(), {200, 0, 0, 255, 200, 0, 0, 255, 100, 0, 0, 128, 100, 0, 0, 128});
    }

    const MenuCursor::Image original{std::vector<byte>(2 * 1 * 4), 2, 1, 1, 0};
    const auto fitted = MenuCursor::Fit(picture, original);
    CHECK(fitted.Width == 2);
    CHECK(fitted.Height == 1);
    CHECK(fitted.HotX == 1);

    // Straight alpha: the colour is the same under both covers.
    CHECK(fitted.Rgba == std::vector<byte>{200, 0, 0, 255, 199, 0, 0, 128});
}

// A big picture's colours overflowed an int.
TEST_CASE("MenuCursorTests.ABigPictureKeepsItsColour")
{
    constexpr int Side = 3000;
    const Formats::Png::Image picture{Side, Side, std::vector<byte>(Side * Side * 4, 255)};
    const MenuCursor::Image original{std::vector<byte>(4), 1, 1, 0, 0};
    CHECK(MenuCursor::Fit(picture, original).Rgba == std::vector<byte>{255, 255, 255, 255});
}

TEST_CASE("MenuCursorTests.APictureSmallerThanTheCursorCoversIt")
{
    const Formats::Png::Image picture{1, 1, {10, 20, 30, 255}};
    const MenuCursor::Image original{std::vector<byte>(3 * 3 * 4), 3, 3, 0, 0};
    const auto fitted = MenuCursor::Fit(picture, original);
    CHECK(fitted.Rgba.front() == 10);
    CHECK(fitted.Rgba.back() == 255);
}
