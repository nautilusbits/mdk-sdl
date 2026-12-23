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
