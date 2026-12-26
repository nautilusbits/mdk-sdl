#include <array>
#include <memory>
#include <string>
#include <vector>

#include <doctest.h>

#include "core/Numerics.h"
#include "formats/Glb.h"
#include "formats/Model.h"
#include "game/mods/ModSkin.h"

using namespace Mdk;
using namespace Mdk::Formats;
using namespace Mdk::Game::Mods;

// A mod's skin over a model's parts: joints named as parts carry the vertices they weigh.
namespace
{
    constexpr float Tolerance = 1e-3f;

    void Near(Vector3 expected, Vector3 actual)
    {
        INFO("got " << actual.X << " " << actual.Y << " " << actual.Z);
        CHECK(Vector3::Distance(expected, actual) < Tolerance);
    }

    std::shared_ptr<Model> Body()
    {
        auto model = std::make_shared<Model>();
        model->Name = "KURT";
        for (const char* name : {"CHEST", "HEAD"})
        {
            auto part = std::make_shared<Model::Part>();
            part->Name = name;
            part->Vertices = {Vector3(0, 0, 0), Vector3(2, 0, 0), Vector3(0, 3, 0), Vector3(0, 0, 4)};
            part->TriangleIndices = {0, 1, 2, 0, 1, 3, 0, 2, 3, 1, 2, 3};
            model->PartList.push_back(part);
        }

        return model;
    }

    // One triangle: a corner of CHEST's, one of HEAD's (bound 5 up in glTF), one of both.
    Glb::Scene Skinned(const std::string& second)
    {
        Glb::Primitive primitive{{Vector3(1, 0, 0), Vector3(1, 5, 0), Vector3(1, 5, 0)}, {{}, {}, {}}, {0, 1, 2}, -1,
            {{{0, 0, 0, 0}, {1, 0, 0, 0}}, {{1, 0, 0, 0}, {1, 0, 0, 0}}, {{0, 1, 0, 0}, {0.5f, 0.5f, 0, 0}}}};
        return {{Glb::Mesh{"SUIT", {primitive}, {{"chest", Matrix4x4::Identity()}, {second, Matrix4x4::CreateTranslation(0, -5, 0)}}}}, {}};
    }

    std::vector<std::vector<Vector3>> Moved(const Model& model, Vector3 head)
    {
        auto pose = model.RestPose();
        for (auto& v : pose[1])
        {
            v += head;
        }

        return pose;
    }
}

TEST_CASE("ModSkinTests.JointsFollowTheirParts")
{
    auto model = Body();
    std::vector<std::string> unknown;
    auto skin = ModSkin::Of(Skinned("HEAD"), *model, unknown);

    REQUIRE(skin != nullptr);
    CHECK(unknown.empty());

    // glTF's 5 up is MDK's z 5; HEAD's rest is 5 lower, then the pose lifts it 10.
    const auto& posed = skin->Pose(Moved(*model, Vector3(0, 0, 10)));
    Near(Vector3(1, 0, 0), posed[0]);
    Near(Vector3(1, 0, 10), posed[1]);
    Near(Vector3(1, 0, 7.5f), posed[2]);
    REQUIRE(skin->Batches.size() == 1);
    CHECK(skin->Batches[0].Surface == static_cast<int>(skin->Surfaces.size()) - 1);
}

TEST_CASE("ModSkinTests.UnknownJointsLeaveTheirShareToTheOthers")
{
    auto model = Body();
    std::vector<std::string> unknown;
    auto skin = ModSkin::Of(Skinned("TAIL"), *model, unknown);

    REQUIRE(skin != nullptr);
    CHECK(unknown == std::vector<std::string>{"TAIL"});
    Near(Vector3(1, 0, 5), skin->Pose(Moved(*model, Vector3(0, 0, 10)))[2]);
}

// A model with its own animations (Kurt in the levels): no original's parts.
TEST_CASE("ModSkinTests.MovesByItsOwnClips")
{
    auto scene = Skinned("MUZZLE");
    auto& mesh = scene.Meshes[0];
    mesh.Joints[1].Bind = Matrix4x4::CreateTranslation(0, -5, 0);
    const auto still = Matrix4x4::Identity();
    mesh.Clips = {{"K_RUN", {{still, still}, {still, Matrix4x4::CreateTranslation(0, 4, 0)}}}};
    auto skin = ModSkin::Of(scene);

    REQUIRE(skin != nullptr);
    CHECK(skin->Has("k_run"));
    CHECK(!skin->Has("K_FALL"));
    Near(Vector3(1, 0, 5), skin->Pose("K_RUN", 0.f)[1]);
    // Between two frames, half the way; past the last, the last.
    Near(Vector3(1, 0, 7), skin->Pose("K_RUN", 0.5f)[1]);
    Near(Vector3(1, 0, 9), skin->Pose("K_RUN", 7.f)[1]);
    REQUIRE(skin->At("MUZZLE").has_value());
    Near(Vector3(0, 0, 9), *skin->At("MUZZLE"));
    CHECK(!skin->At("TAIL").has_value());

    mesh.Clips.clear();
    CHECK(ModSkin::Of(scene) == nullptr);
}

// Turbo's longer steps over the run's, and a new animation fading in over the old one's pose.
TEST_CASE("ModSkinTests.MixesClips")
{
    auto scene = Skinned("MUZZLE");
    const auto still = Matrix4x4::Identity();
    auto up = [&](float z) { return std::vector<std::vector<Matrix4x4>>{{still, Matrix4x4::CreateTranslation(0, z, 0)}}; };
    scene.Meshes[0].Clips = {{"K_RUN", up(0)}, {"K_RUN_FAST", up(4)}, {"K_FALL", up(8)}};
    auto skin = ModSkin::Of(scene);
    REQUIRE(skin != nullptr);

    Near(Vector3(1, 0, 6), skin->Pose({.Clip = "K_RUN", .Other = "K_RUN_FAST", .OtherShare = 0.25f})[1]);

    // Kept at 6; the fall is at 13.
    skin->Keep();
    Near(Vector3(1, 0, 9.5f), skin->Pose({.Clip = "K_FALL", .KeptShare = 0.5f})[1]);
    Near(Vector3(1, 0, 13), skin->Pose("K_FALL", 0.f)[1]);
}

// The arm after the view: a joint tipped down about its own place, the kept pose without it.
TEST_CASE("ModSkinTests.TipsJoints")
{
    auto scene = Skinned("MUZZLE");
    scene.Meshes[0].Joints[1].Bind = Matrix4x4::CreateTranslation(0, -5, 0);
    scene.Meshes[0].Clips = {{"K_SHOT", {std::vector<Matrix4x4>(2, Matrix4x4::Identity())}}};
    auto skin = ModSkin::Of(scene);
    REQUIRE(skin != nullptr);
    Near(Vector3(1, 0, 5), skin->Pose("K_SHOT", 0.f)[1]);

    static constexpr std::array Gun{"MUZZLE", "NOT THERE"};
    const ModSkin::Mix down{.Clip = "K_SHOT", .Turns = {{Gun, "MUZZLE", 90.f}}};
    Near(Vector3(0, 0, 4), skin->Pose(down)[1]);

    skin->Keep();
    Near(Vector3(1, 0, 5), skin->Pose({.Clip = "K_SHOT", .KeptShare = 1.f})[1]);
}

// A body and a gun of skins of their own share the joints' names: both tip.
TEST_CASE("ModSkinTests.TipsTheJointsOfEveryMesh")
{
    auto scene = Skinned("MUZZLE");
    scene.Meshes[0].Joints[1].Bind = Matrix4x4::CreateTranslation(0, -5, 0);
    scene.Meshes[0].Clips = {{"K_SHOT", {std::vector<Matrix4x4>(2, Matrix4x4::Identity())}}};
    scene.Meshes.push_back(scene.Meshes[0]);
    auto skin = ModSkin::Of(scene);
    REQUIRE(skin != nullptr);

    static constexpr std::array Gun{"MUZZLE"};
    const auto& posed = skin->Pose({.Clip = "K_SHOT", .Turns = {{Gun, "MUZZLE", 90.f}}});
    REQUIRE(posed.size() == 6);
    Near(Vector3(0, 0, 4), posed[1]);
    Near(Vector3(0, 0, 4), posed[4]);
}

// Animations without a frame, and a skin without a triangle, have nothing to show.
TEST_CASE("ModSkinTests.DropsEmptyOnes")
{
    auto scene = Skinned("HEAD");
    const std::vector<Matrix4x4> pose(2, Matrix4x4::Identity());
    scene.Meshes[0].Clips = {{"K_RUN", {}}, {"K_FALL", {pose}}};
    auto skin = ModSkin::Of(scene);
    REQUIRE(skin != nullptr);
    CHECK(!skin->Has("K_RUN"));

    scene.Meshes[0].Primitives[0].Indices.clear();
    CHECK(ModSkin::Of(scene) == nullptr);
}

// The same name twice doesn't fit the joints: that animation goes.
TEST_CASE("ModSkinTests.DropsClipsOfOneName")
{
    auto scene = Skinned("HEAD");
    const std::vector<Matrix4x4> pose(2, Matrix4x4::Identity());
    scene.Meshes[0].Clips = {{"K_RUN", {pose}}, {"k_run", {pose}}, {"K_FALL", {pose}}};
    auto skin = ModSkin::Of(scene);

    REQUIRE(skin != nullptr);
    CHECK(!skin->Has("K_RUN"));
    CHECK(skin->Has("K_FALL"));
}

TEST_CASE("ModSkinTests.NoPartNamedKeepsTheOriginal")
{
    std::vector<std::string> unknown;
    auto scene = Glb::Scene{{Glb::Mesh{"HAT", {{{{}, {}, {}}, {{}, {}, {}}, {0, 1, 2}, -1, {}}}, {}}}, {}};
    CHECK(ModSkin::Of(scene, *Body(), unknown) == nullptr);
}

// Each batch is a draw every frame: primitives of one surface join, empty ones go.
TEST_CASE("ModSkinTests.PrimitivesOfOneSurfaceJoin")
{
    auto scene = Skinned("HEAD");
    auto& primitives = scene.Meshes[0].Primitives;
    primitives.push_back(primitives[0]);
    primitives.push_back({{}, {}, {}, 0, {}});
    std::vector<std::string> unknown;
    auto skin = ModSkin::Of(scene, *Body(), unknown);

    REQUIRE(skin != nullptr);
    REQUIRE(skin->Batches.size() == 1);
    CHECK(skin->Batches[0].Corners == std::vector<int>{0, 1, 2, 3, 4, 5});
}
