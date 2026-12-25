#include <doctest.h>

#include <chrono>
#include <new>
#include <string>
#include <thread>
#include <vector>

#include "core/Files.h"
#include "engine/render/TextureBlocks.h"
#include "game/mods/BlockCache.h"
#include "shared/TempDir.h"

using namespace Mdk;
using namespace Mdk::Game::Mods;
using Mdk::Tests::TempDir;
using Engine::Render::BlockKind;
using Engine::Render::TextureBlocks;
using Game::HdTextures::HdImage;

// The mods' textures compressed once, then read from the user's folder.

namespace
{
    constexpr int Side = 64;
    // 64 x 64 down to 1 x 1 in blocks of 16 bytes: 256 + 64 + 16 + 4 + 1 + 1 + 1.
    constexpr size_t ChainBytes = 343 * 16;

    HdImage Picture(byte red, int side = Side)
    {
        std::vector<byte> rgba;
        for (int i = 0; i < side * side; i++)
        {
            rgba.insert(rgba.end(), {red, static_cast<byte>(i % side), static_cast<byte>(i / side), 255});
        }

        return HdImage{side, side, 1, std::move(rgba)};
    }

    // Files' times and the clock differ by its tick (16 ms on Windows).
    void PassTime() { std::this_thread::sleep_for(std::chrono::milliseconds(50)); }

    // A cache in a folder of its own, counting the images it decodes and announces.
    struct Fixture
    {
        TempDir Temp{"mdk-blocks-"};
        std::string Folder = BlockCache::FolderIn(Temp.Path());
        int Decoded = 0;
        int Announced = 0;

        std::optional<HdImage> Get(const std::vector<byte>& png, BlockKind kind = BlockKind::Bc7, int side = Side,
            const std::string& variant = "", const BlockCache::Relief& relief = {})
        {
            BlockCache cache(Folder, kind, [this](int count) { Announced = count; });
            return cache.Get(png, variant, [&]
            {
                Decoded++;
                return Picture(png[0], side);
            }, relief);
        }

        std::vector<std::string> Files() const { return Directory::GetFiles(Folder, "*"); }
    };
}

TEST_CASE("BlockCacheTests.CompressesOnceThenReads")
{
    for (const auto kind : {BlockKind::Bc7, BlockKind::Astc})
    {
        Fixture fixture;

        const auto first = fixture.Get({1, 2, 3}, kind);
        const auto second = fixture.Get({1, 2, 3}, kind);

        REQUIRE(second.has_value());
        REQUIRE(second->Blocks != nullptr);
        CHECK(fixture.Decoded == 1);
        CHECK(fixture.Announced == 1);
        CHECK(second->Rgba.empty());
        CHECK(second->Width == Side);
        CHECK(second->Blocks->Size() == ChainBytes);
        CHECK(second->Blocks->Bytes() == first->Blocks->Bytes());
        CHECK(second->Name == first->Name);
        CHECK(fixture.Files().size() == 1);
    }
}

TEST_CASE("BlockCacheTests.CompressesAChangedImage")
{
    Fixture fixture;

    const auto old = fixture.Get({1});
    const auto changed = fixture.Get({2});

    CHECK(fixture.Decoded == 2);
    CHECK(changed->Name != old->Name);
}

TEST_CASE("BlockCacheTests.KeepsTheReliefAndItsVariant")
{
    Fixture fixture;
    const auto relief = [](const HdImage& image) { return std::vector<byte>(image.Rgba.size(), 188); };

    fixture.Get({1}, BlockKind::Bc7, Side, "-relief16", relief);
    const auto read = fixture.Get({1}, BlockKind::Bc7, Side, "-relief16", relief);
    const auto flat = fixture.Get({1});

    CHECK(fixture.Decoded == 2);
    CHECK(read->Blocks->Size() == 2 * ChainBytes);
    CHECK(flat->Blocks->Size() == ChainBytes);
}

TEST_CASE("BlockCacheTests.MakesABrokenFileAgain")
{
    Fixture fixture;
    fixture.Get({1});
    const auto path = fixture.Files().at(0);
    const auto whole = File::ReadAllBytes(path);

    for (const auto size : {size_t{0}, size_t{5}, size_t{12}, whole.size() / 2, whole.size() - 1})
    {
        File::WriteAllBytes(path, std::span(whole).first(size));

        CHECK(fixture.Get({1})->Blocks != nullptr);
        CHECK(File::ReadAllBytes(path) == whole);
    }

    CHECK(fixture.Decoded == 6);
}

// The GPU takes whole blocks of 4 texels only.
TEST_CASE("BlockCacheTests.FitsOddSidesToBlocks")
{
    Fixture fixture;

    const auto larger = fixture.Get({1}, BlockKind::Bc7, 66);
    const auto smaller = fixture.Get({2}, BlockKind::Astc, 65);

    REQUIRE(larger->Blocks != nullptr);
    CHECK(larger->Width == 68);
    REQUIRE(smaller->Blocks != nullptr);
    CHECK(smaller->Height == 64);
    CHECK(fixture.Get({1}, BlockKind::Bc7, 66)->Width == 68);
    CHECK(fixture.Decoded == 2);
}

TEST_CASE("BlockCacheTests.LeavesTinyImages")
{
    Fixture fixture;

    CHECK(fixture.Get({1}, BlockKind::Bc7, 32)->Rgba.size() == 32 * 32 * 4);
    CHECK_FALSE(Directory::Exists(fixture.Folder));
}

// The cache's folder can't be made: a file stands there.
TEST_CASE("BlockCacheTests.WorksWithoutAFolder")
{
    Fixture fixture;
    File::WriteAllText(Path::Combine(fixture.Temp.Path(), "cache"), "");

    CHECK(fixture.Get({1})->Blocks != nullptr);
    CHECK(fixture.Get({1})->Blocks != nullptr);
    CHECK(fixture.Decoded == 2);
}

TEST_CASE("BlockCacheTests.PrunesTheLongestUnused")
{
    Fixture fixture;
    fixture.Get({1});
    const auto old = fixture.Files().at(0);
    fixture.Get({2});
    PassTime();
    // Read again: used last.
    fixture.Get({1});

    BlockCache::Prune(fixture.Folder, BlockCache::Size(fixture.Folder) - 1);

    REQUIRE(fixture.Files().size() == 1);
    CHECK(fixture.Files().at(0) == old);

    BlockCache::Clear(fixture.Folder);
    CHECK(BlockCache::Size(fixture.Folder) == 0);
}

// A mod of many images doesn't fill the disk while its level loads.
TEST_CASE("BlockCacheTests.KeepsItsSizeWhileLoading")
{
    Fixture fixture;
    fixture.Get({9});
    const auto old = fixture.Files().at(0);
    PassTime();
    const auto one = BlockCache::Size(fixture.Folder);
    const auto budget = one * 2;
    BlockCache cache(fixture.Folder, BlockKind::Bc7, {}, budget);

    for (byte i = 1; i <= 4; i++)
    {
        CHECK(cache.Get(std::vector<byte>{i}, "", [&] { return Picture(i); })->Blocks != nullptr);
        CHECK(BlockCache::Size(fixture.Folder) <= budget);
    }

    // The older level's file made room; this one's own stay.
    CHECK_FALSE(File::Exists(old));
    CHECK(fixture.Files().size() == 2);
}

TEST_CASE("BlockCacheTests.MakesDamagedTexelsAgain")
{
    Fixture fixture;
    fixture.Get({1});
    const auto path = fixture.Files().at(0);
    const auto whole = File::ReadAllBytes(path);
    auto damaged = whole;
    damaged[damaged.size() - 100] ^= 0xFF;
    File::WriteAllBytes(path, damaged);

    fixture.Get({1});

    CHECK(fixture.Decoded == 2);
    CHECK(File::ReadAllBytes(path) == whole);
}

// No memory for the relief: nothing half made is kept.
TEST_CASE("BlockCacheTests.KeepsNothingWithoutMemory")
{
    Fixture fixture;

    const auto image = fixture.Get({1}, BlockKind::Bc7, Side, "-relief16",
        [](const HdImage&) -> std::vector<byte> { throw std::bad_alloc(); });

    CHECK(image->Blocks == nullptr);
    CHECK(image->Rgba.size() == Side * Side * 4);
    CHECK_FALSE(Directory::Exists(fixture.Folder));
}

TEST_CASE("BlockCacheTests.RefusesAnotherKindsFile")
{
    const auto picture = Picture(1);
    const auto blocks = TextureBlocks::Compress(BlockKind::Astc, Side, Side, picture.Rgba);

    CHECK_THROWS_AS(TextureBlocks::Parse(BlockKind::Bc7, blocks->Bytes()), InvalidDataException);
}
