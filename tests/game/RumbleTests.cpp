#include <memory>
#include <optional>
#include <string>

#include <doctest.h>

#include "engine/audio/AudioDevice.h"
#include "game/Rumble.h"
#include "game/audio/SoundMixer.h"
#include "game/collision/ArenaSpace.h"
#include "game/kurt/Inventory.h"
#include "game/kurt/Kurt.h"
#include "game/kurt/Scope.h"

using namespace Mdk::Game;
using KurtPlayer = Mdk::Game::Kurt::Kurt;
using State = KurtPlayer::State;

namespace
{
    constexpr float Step = 1.f / 60.f;

    struct Player
    {
        Mdk::Engine::Audio::AudioDevice Audio{Mdk::Engine::Audio::Output::Muted};
        Audio::SoundMixer Mixer{Audio, [](const std::string&) { return std::optional<Audio::SoundMixer::Entry>(); }};
        Collision::ArenaSpace Space;
        KurtPlayer Kurt{Space, Mixer, [](auto) { return 1; }};
        Rumble Pad;

        // The pad's command after a step.
        std::optional<Motors> Next()
        {
            Pad.Watch(Kurt);
            return Pad.Step(Step);
        }
    };
}

TEST_CASE("RumbleTests.NothingHappensNothingIsSent")
{
    Player player;
    CHECK_FALSE(player.Next().has_value());
    CHECK_FALSE(player.Next().has_value());
}

TEST_CASE("RumbleTests.AWoundShakesAndEnds")
{
    Player player;
    player.Next();
    player.Kurt.Health -= 5;
    auto light = player.Next();
    REQUIRE(light.has_value());

    // Then only the stop is sent.
    int sent = 0;
    std::optional<Motors> last;
    for (int i = 0; i < 60; i++)
    {
        if (auto next = player.Next())
        {
            sent++;
            last = next;
        }
    }

    CHECK(last == Motors{});
    CHECK(sent <= 2);

    player.Kurt.Health -= 20;
    auto heavy = player.Next();
    REQUIRE(heavy.has_value());
    CHECK(heavy->Low > light->Low);
}

TEST_CASE("RumbleTests.HealingIsSilent")
{
    Player player;
    player.Next();
    player.Kurt.Health += 25;
    CHECK_FALSE(player.Next().has_value());
}

TEST_CASE("RumbleTests.TheGunBuzzesWhileItFiresWithoutFloodingThePad")
{
    Player player;
    player.Kurt.Firing = true;
    int sent = 0;
    for (int i = 0; i < 60; i++)
    {
        sent += player.Next().has_value() ? 1 : 0;
    }

    // The start, then a refresh before the pad stops by itself.
    CHECK(sent >= 1000 / Rumble::HoldMilliseconds);
    CHECK(sent <= 6);
}

TEST_CASE("RumbleTests.TheGunDoesNotCutAnExplosion")
{
    Player player;
    player.Kurt.Firing = true;
    auto gun = player.Next();
    REQUIRE(gun.has_value());
    player.Pad.Explode(2.f, 5.f);
    auto both = player.Next();
    REQUIRE(both.has_value());
    CHECK(both->Low > gun->Low);

    // Back to the gun once it is over.
    std::optional<Motors> last;
    for (int i = 0; i < 60; i++)
    {
        auto next = player.Next();
        last = next.has_value() ? next : last;
    }

    CHECK(last == gun);
}

TEST_CASE("RumbleTests.ExplosionsFadeWithTheDistance")
{
    Rumble near;
    Rumble far;
    Rumble away;
    near.Explode(1.f, 5.f);
    far.Explode(1.f, 40.f);
    away.Explode(1.f, 500.f);
    CHECK(near.Step(Step)->Low > far.Step(Step)->Low);
    CHECK_FALSE(away.Step(Step).has_value());
}

TEST_CASE("RumbleTests.HardLandingsAreHarder")
{
    Player soft;
    Player hard;
    soft.Next();
    hard.Next();
    soft.Kurt.Current = State::Land;
    hard.Kurt.Current = State::HardLand;
    CHECK(soft.Next()->Low < hard.Next()->Low);
}

TEST_CASE("RumbleTests.ASniperShotKicksButLeavingTheScopeDoesNot")
{
    Player player;
    player.Kurt.Sniping = true;
    player.Kurt.Scope->ClipRounds = 3;
    player.Next();
    player.Kurt.Scope->ClipRounds = 2;
    CHECK(player.Next().has_value());

    // Another ammo empties the clip.
    Player changes;
    changes.Kurt.Sniping = true;
    changes.Kurt.Scope->ClipRounds = 3;
    changes.Next();
    changes.Kurt.Inventory->SelectedAmmo++;
    changes.Kurt.Scope->ClipRounds = 0;
    CHECK_FALSE(changes.Next().has_value());

    Player leaves;
    leaves.Kurt.Sniping = true;
    leaves.Kurt.Scope->ClipRounds = 3;
    leaves.Next();
    leaves.Kurt.Sniping = false;
    leaves.Kurt.Scope->ClipRounds = 0;
    CHECK_FALSE(leaves.Next().has_value());
}
