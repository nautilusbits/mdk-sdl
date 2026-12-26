#include <doctest.h>

#include "engine/audio/AudioDevice.h"
#include "game/Angles.h"
#include "game/audio/SoundMixer.h"
#include "game/collision/ArenaSpace.h"
#include "game/kurt/Kurt.h"
#include "game/kurt/KurtModel.h"
#include "game/kurt/KurtSprite.h"

#include <optional>
#include <string>
#include <tuple>

using namespace Mdk;
using namespace Mdk::Engine::Audio;
using namespace Mdk::Game;
using namespace Mdk::Game::Audio;
using namespace Mdk::Game::Collision;
using Mdk::Game::Kurt::KurtModel;
using Mdk::Game::Kurt::KurtSprite;
using KurtState = Mdk::Game::Kurt::Kurt::State;

namespace Mdk::Game::Kurt
{
    // KurtSprite's private animation table (reflection in the C#).
    struct KurtSpriteTestsProbe
    {
        static std::string Name(Kurt::State state) { return Animation(state).Name; }

        static bool Once(Kurt::State state) { return Animation(state).Repeat == KurtSprite::Repeat::Once; }

    private:
        static KurtSprite::StateAnimation Animation(Kurt::State state)
        {
            KurtSprite::StateAnimation animation;
            REQUIRE(KurtSprite::Animations().TryGetValue(state, animation));
            return animation;
        }
    };
}

// Kurt's sprite: the rows at and below his feet (the shadow) drawn in front of the floor.
namespace
{
    const Vector3 Feet(100.f, 200.f, 50.f);

    AudioDevice& Device()
    {
        static AudioDevice device(Output::Muted);
        return device;
    }

    // The follow camera: 8 behind, 6 above.
    const Vector3 Eye = Feet + Vector3(0.f, -8.f, 6.f);

    Vector3 Forward() { return Vector3::Normalize(Feet - Eye); }

    Vector3 SpriteUp() { return Vector3::Normalize(Vector3::UnitZ() - Forward() * Forward().Z); }

    float Depth() { return Vector3::Dot(Feet - Eye, Forward()); }

    // The shadow's bottom row, 0.6 below the feet on the sprite's plane (facing the eye).
    Vector3 Bottom() { return Feet - SpriteUp() * 0.6f; }

    Vector3 Moved(float scale) { return Eye + (Bottom() - Eye) * scale; }
}

TEST_CASE("KurtSpriteTests.ShadowStaysAboveTheFloor")
{
    for (float bump : {0.f, 0.5f})
    {
        CAPTURE(bump);
        auto moved = Moved(KurtSprite::Nearer(Depth(), std::nullopt));

        CHECK(moved.Z > Feet.Z + bump);
    }
}

TEST_CASE("KurtSpriteTests.ShadowStaysAboveADownhill")
{
    // The floor falls away from the camera at 30°: higher than the feet between them.
    auto slope = MathF::Tan(DegreesToRadians(30.f));
    auto floorAt = [slope](float y) { return Feet.Z + (Feet.Y - y) * slope; };
    auto direction = Bottom() - Eye;
    auto t = (floorAt(Eye.Y) - Eye.Z) / (direction.Z + direction.Y * slope);
    auto floorDepth = Vector3::Dot(direction * t, Forward());

    auto moved = Moved(KurtSprite::Nearer(Depth(), floorDepth));

    CHECK(moved.Z > floorAt(moved.Y));
}

TEST_CASE("KurtSpriteTests.BodyStaysInFrontOfACrest")
{
    // Kurt has stepped off a flat top onto a slope, 0.3 below the top's plane: the ray to his
    // ankles (0.1 above the feet) meets the top's edge first.
    constexpr float top = 0.3f;
    auto ankles = Feet + SpriteUp() * 0.1f;
    auto direction = ankles - Eye;
    auto t = (Feet.Z + top - Eye.Z) / direction.Z;
    CHECK(t >= 0.f);
    CHECK(t <= 1.f);

    auto moved = Eye + direction * KurtSprite::InFront(Depth(), Vector3::Dot(direction * t, Forward()));

    CHECK(moved.Z > Feet.Z + top);
}

// damp_animate (0x4646a4) draws K_SIDE unmirrored both ways: the gun stays in his right hand.
// Only the demo's left roll is mirrored.
TEST_CASE("KurtSpriteTests.MirrorsOnlyTheLeftRoll")
{
    const std::tuple<KurtState, float, float> cases[] = {
        {KurtState::Side, -1.f, 1.f},
        {KurtState::Side, 1.f, 1.f},
        {KurtState::RollLeft, 0.f, -1.f},
        {KurtState::RollRight, 0.f, 1.f},
    };
    for (auto [state, strafe, mirror] : cases)
    {
        CAPTURE(strafe);
        ArenaSpace space;
        SoundMixer mixer(Device(), [](const std::string&) { return std::optional<SoundMixer::Entry>(); });
        auto kurt = std::make_shared<Mdk::Game::Kurt::Kurt>(space, mixer, [](auto) { return 1; });
        kurt->Current = state;
        kurt->StrafeSpeed = strafe;

        CHECK(KurtSprite::Mirror(*kurt) == mirror);
    }
}

// The 3D Kurt's foot sank into a slope he ran up: it lifts him; a foot in the air doesn't pull him down.
TEST_CASE("KurtSpriteTests.AFootUnderTheFloorLiftsTheModel")
{
    CHECK(KurtModel::Lift(10.f, 10.42f) == doctest::Approx(0.5f));
    CHECK(KurtModel::Lift(10.f, 9.5f) == 0.f);
    CHECK(KurtModel::Lift(10.f, 14.f) == 1.f);
}

// Looking up or down, the 3D Kurt's gun stayed level: the sprite's seemed to aim where he looked.
TEST_CASE("KurtSpriteTests.TheModelsGunFollowsTheView")
{
    for (const auto* clip : {"K_STILL", "K_SHOT", "K_RUNFIR", "K_SIDE"})
    {
        CAPTURE(clip);
        CHECK(KurtModel::AimOf(clip, -30.f) == -30.f);
        CHECK(KurtModel::AimOf(clip, 40.f) == 40.f);
        CHECK(KurtModel::AimOf(clip, 89.f) < 89.f);
    }

    CHECK(KurtModel::AimOf("K_RUN", 40.f) == 0.f);
    CHECK(KurtModel::AimOf("K_IDLE", 40.f) == 0.f);

    // The gun turns by all of it, the trunk by less.
    auto gun = 0.f;
    const auto turns = KurtModel::Aiming(40.f);
    for (const auto& turn : turns)
    {
        gun += turn.Down;
    }

    CHECK(gun == doctest::Approx(40.f));
    CHECK(turns.front().Down < 20.f);
}

// Running uphill, the 3D Kurt hopped: a foot ahead went under the slope and lifted all of him.
// His legs follow the slope, his body stays.
TEST_CASE("KurtSpriteTests.TheModelsFeetFollowTheSlope")
{
    // Up 0.5 a unit ahead.
    const auto slope = KurtModel::SlopeOf(Vector3(-0.5f, 0.f, 1.f), 0.f);
    CHECK(slope.X == doctest::Approx(0.5f));
    CHECK(KurtModel::Slanted(Vector3(1.f, 0.f, 0.f), slope).Z == doctest::Approx(0.5f));
    CHECK(KurtModel::Slanted(Vector3(-1.f, 0.f, 0.f), slope).Z == doctest::Approx(-0.5f));
    CHECK(KurtModel::Slanted(Vector3(1.f, 0.f, 3.f), slope).Z == 3.f);

    // Turned left, the same slope falls to his right.
    const auto aside = KurtModel::SlopeOf(Vector3(-0.5f, 0.f, 1.f), 90.f);
    CHECK(aside.X == doctest::Approx(0.f));
    CHECK(aside.Y == doctest::Approx(-0.5f));

    // A wall's edge doesn't stretch the legs.
    CHECK(KurtModel::SlopeOf(Vector3(-1.f, 0.f, 0.1f), 0.f).Length() == doctest::Approx(1.f));
}

// Sliding down a tunnel, the 3D Kurt jerked: he took each triangle's slope at once, and stood level
// where the floor was missed.
TEST_CASE("KurtSpriteTests.TheLyingModelTurnsSmoothly")
{
    const auto level = Vector3::UnitZ();
    const auto steep = Vector3::Normalize(Vector3(-1.f, 0.f, 1.f));

    const auto half = KurtModel::Leaning(level, steep, 0.5f);
    CHECK(half.Length() == doctest::Approx(1.f));
    CHECK(half.X < 0.f);
    CHECK(half.X > steep.X);

    // A gap in the floor.
    CHECK(KurtModel::Leaning(steep, std::nullopt, 0.5f).X == doctest::Approx(steep.X));

    // A back face counts as the front.
    CHECK(KurtModel::Leaning(level, steep * -1.f, 1.f).X == doctest::Approx(steep.X));
}

// The chute's folded lines were a quarter of the 3D Kurt's triangles, drawn all the time.
TEST_CASE("KurtSpriteTests.FoldedPartsArentDrawn")
{
    using Mdk::Engine::Render::Vertex;
    const std::array folded{Vertex(Vector3(1.f, 0.f, 3.f), Vector2()), Vertex(Vector3(1.01f, 0.f, 3.f), Vector2())};
    const std::array open{Vertex(Vector3(1.f, 0.f, 3.f), Vector2()), Vertex(Vector3(1.f, 2.f, 3.f), Vector2())};
    CHECK(KurtModel::Folded(folded));
    CHECK_FALSE(KurtModel::Folded(open));
}

// Lying on a slope, the 3D Kurt's legs or head sank into it.
TEST_CASE("KurtSpriteTests.ALyingModelFollowsTheSlope")
{
    const Vector3 slope(0.6f, 0.f, 0.8f);
    const auto up = Vector3::Transform(Vector3::UnitZ(), KurtModel::Tilt(slope));
    CHECK(up.X == doctest::Approx(0.6f));
    CHECK(up.Z == doctest::Approx(0.8f));

    const auto ahead = Vector3::Transform(Vector3(1.f, 0.f, 0.f), KurtModel::Tilt(slope * -1.f));
    CHECK(Vector3::Dot(ahead, slope) == doctest::Approx(0.f));
    CHECK(KurtModel::Tilt(Vector3::UnitZ()) == Matrix4x4::Identity());
}

// The 3D Kurt sank into the snowboard where the track sloped or banked: his soles lie on its deck.
TEST_CASE("KurtSpriteTests.ARidersFeetStayOnTheTiltedBoard")
{
    constexpr auto deck = 0.25f;
    const auto board = Matrix4x4::CreateRotationY(0.5f) * Matrix4x4::CreateTranslation(10.f, 20.f, 30.f);
    const auto rider = KurtModel::OnDeck(board, deck);

    const Vector3 sole(1.f, 0.5f, 0.f);
    const auto onBoard = Vector3::Transform(Vector3(1.f, 0.5f, deck), board);
    CHECK(Vector3::Distance(Vector3::Transform(sole, rider), onBoard) == doctest::Approx(0.f));
}

// The model's run steps faster than the sprite's, round and round, backwards too.
TEST_CASE("KurtSpriteTests.TheModelsRunKeepsItsStride")
{
    constexpr auto frames = 24.f;
    CHECK(KurtModel::StrideAt(0.f, 0.f, frames) == 0.f);
    CHECK(KurtModel::StrideAt(10.f, 0.f, frames) == doctest::Approx(12.5f));
    CHECK(KurtModel::StrideAt(20.f, 0.f, frames) == doctest::Approx(1.f));
    CHECK(KurtModel::StrideAt(-5.f, 0.f, frames) == doctest::Approx(17.75f));

    // Firing starts the animation again: the shift keeps the legs where they were.
    CHECK(KurtModel::StrideAt(0.f, 16.f, frames) == doctest::Approx(16.f));
}

// Turbo doubles the speed but not the animation's: longer steps come with it.
TEST_CASE("KurtSpriteTests.TurboTakesTheModelsFastSteps")
{
    CHECK(KurtModel::FastShare(20.f) == 0.f);
    CHECK(KurtModel::FastShare(-30.f) == doctest::Approx(0.5f));
    CHECK(KurtModel::FastShare(60.f) == 1.f);
    CHECK(KurtModel::FadeShare(0.f) == 1.f);
    CHECK(KurtModel::FadeShare(1.f) == 0.f);
    // The game's clock went back (a save loaded): over, not stuck in the old pose.
    CHECK(KurtModel::FadeShare(-1.f) == 0.f);
    // A jump's crouch (2 frames) isn't swallowed, the chute's lines don't outlast it.
    CHECK(KurtModel::FadeOf("K_RUN", "K_RJMP") < KurtModel::FadeOf("K_RUN", "K_STILL"));
    CHECK(KurtModel::FadeOf("K_CHUTE", "K_HANG") < KurtModel::FadeOf("K_CHUTE", "K_CHUTEC"));
}

// Issue #20: braking, Kurt flickered. damp_animate (0x4646a4, state 0x32a) plays K_BSLIDE's 3
// frames once and holds the last; the port looped them 10 times a second.
TEST_CASE("KurtSpriteTests.TheBrakeHoldsItsLastFrame")
{
    using Mdk::Game::Kurt::KurtSpriteTestsProbe;

    CHECK(KurtSpriteTestsProbe::Name(KurtState::SlideBrake) == "K_BSLIDE");
    CHECK(KurtSpriteTestsProbe::Once(KurtState::SlideBrake));
}

TEST_CASE("KurtSpriteTests.CloseUpStaysInFront")
{
    auto nearer = KurtSprite::Nearer(1.f, std::nullopt);
    CHECK(nearer >= 0.1f);
    CHECK(nearer <= 1.f);
}
