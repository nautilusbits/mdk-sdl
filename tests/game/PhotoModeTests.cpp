#include <filesystem>
#include <string>

#include <doctest.h>

#include "core/DotNet.h"
#include "core/Files.h"
#include "engine/platform/GamepadMap.h"
#include "engine/platform/Input.h"
#include "game/PhotoMode.h"

using namespace Mdk;
using namespace Mdk::Engine::Platform;
using Mdk::Game::PhotoMode;

namespace
{
    constexpr float Frame = 1.f / 60.f;
    constexpr float Field = 71.5f;

    PhotoMode Open(PhotoMode::Subject kurt = PhotoMode::Subject::Shown)
    {
        return PhotoMode(Vector3(1.f, 2.f, 3.f), Vector3(0.f, 1.f, 0.f), Field, kurt);
    }

    // A second of frames.
    void Run(PhotoMode& photo, Input& input)
    {
        for (int i = 0; i < 60; i++)
        {
            photo.Update(input, Frame);
        }
    }
}

TEST_CASE("PhotoModeTests.StartsAtTheGamesCamera")
{
    auto photo = Open();
    CHECK(photo.Camera().Position == Vector3(1.f, 2.f, 3.f));
    CHECK(photo.Camera().Yaw == doctest::Approx(90.f));
    CHECK(photo.Camera().Pitch == doctest::Approx(0.f));
    CHECK(photo.Camera().FieldOfView == Field);
    CHECK(photo.ShowsKurt());
}

TEST_CASE("PhotoModeTests.FliesForwardAndUp")
{
    auto photo = Open();
    Input input;
    input.Hold(Key::Forward, Input::State::Down);
    input.Hold(Key::ItemNext, Input::State::Down);
    Run(photo, input);
    CHECK(photo.Camera().Position.Y > 10.f);
    CHECK(photo.Camera().Position.Z > 10.f);
    CHECK(photo.Camera().Position.X == doctest::Approx(1.f).epsilon(0.01));
}

TEST_CASE("PhotoModeTests.ZoomsWithinItsLimits")
{
    auto photo = Open();
    Input input;
    input.Hold(Key::ZoomIn, Input::State::Down);
    for (int i = 0; i < 10; i++)
    {
        Run(photo, input);
    }

    CHECK(photo.Camera().FieldOfView == 10.f);

    input.Hold(Key::ZoomIn, Input::State::Up);
    input.Hold(Key::ZoomOut, Input::State::Down);
    for (int i = 0; i < 10; i++)
    {
        Run(photo, input);
    }

    CHECK(photo.Camera().FieldOfView == 100.f);
}

TEST_CASE("PhotoModeTests.TheKeysAskForAPhotoHideKurtAndLeave")
{
    auto photo = Open();
    Input input;
    CHECK(photo.Update(input, Frame) == PhotoMode::Request::None);

    input.BeginFrame();
    input.Press(Key::Fire);
    CHECK(photo.Update(input, Frame) == PhotoMode::Request::Take);

    input.BeginFrame();
    input.Press(Key::Sniper);
    CHECK(photo.Update(input, Frame) == PhotoMode::Request::None);
    CHECK_FALSE(photo.ShowsKurt());

    input.BeginFrame();
    input.Press(MenuKey::Back);
    CHECK(photo.Update(input, Frame) == PhotoMode::Request::Leave);
}

TEST_CASE("PhotoModeTests.TheHintNamesTheDeviceUsedAndTheSavedFile")
{
    auto photo = Open();
    Input input;
    CHECK(photo.Hint(input)[1] == "Photo: Left mouse   Hide Kurt: Right mouse   Back: Esc");

    input.BeginFrame();
    input.SetPadButton(PadButton::DpadUp, Input::State::Down);
    photo.Update(input, Frame);
    CHECK(photo.Hint(input)[0].starts_with("Up: RB   Down: LB   "));
    CHECK(photo.Hint(input)[1] == "Photo: RT   Hide Kurt: LT   Back: B");

    photo.Notify("Saved x.png");
    REQUIRE(photo.Notice() != nullptr);
    CHECK(*photo.Notice() == "Saved x.png");
    for (int i = 0; i < 4; i++)
    {
        Run(photo, input);
    }

    CHECK(photo.Notice() == nullptr);
}

TEST_CASE("PhotoModeTests.WithoutKurtHisKeyDoesNothing")
{
    auto photo = Open(PhotoMode::Subject::Absent);
    Input input;
    input.Press(Key::Sniper);
    photo.Update(input, Frame);
    CHECK_FALSE(photo.ShowsKurt());
    CHECK(photo.Hint(input)[1] == "Photo: Left mouse   Back: Esc");
}

TEST_CASE("PhotoModeTests.AlwaysRunDoesNotHurryTheCamera")
{
    auto photo = Open();
    Input input;
    input.ToggleRun();
    input.Hold(Key::Forward, Input::State::Down);
    Run(photo, input);
    CHECK(photo.Camera().Position.Y == doctest::Approx(17.f).epsilon(0.01));
}

TEST_CASE("PhotoModeTests.PhotosOfOneSecondKeepApart")
{
    auto folder = (std::filesystem::temp_directory_path() / "mdk-photo-test").string();
    auto first = PhotoMode::PathIn(folder) + PhotoMode::Extension;
    File::WriteAllBytes(first, {});
    auto second = PhotoMode::PathIn(folder) + PhotoMode::Extension;
    CHECK(first != second);
    CHECK_FALSE(PhotoMode::Convert(folder + "/none.bmp", second));
    std::filesystem::remove_all(folder);
}
