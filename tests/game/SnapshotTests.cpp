#include <limits>
#include <memory>
#include <string>
#include <vector>

#include <doctest.h>
#include <json.hpp>

#include "core/Dictionary.h"
#include "core/Numerics.h"
#include "game/objects/MdkObject.h"
#include "game/scripts/Snapshot.h"

using namespace Mdk;
using namespace Mdk::Game::Objects;
using namespace Mdk::Game::Scripts;

// Full saves' packing of objects (snapshot.gd): fields, references between objects and to the
// arenas' script objects survive a round trip through JSON text.
namespace
{
    constexpr const char* ControllerKey = "arena:HMO_1";

    std::shared_ptr<MdkObject> Alien(const std::string& type)
    {
        auto obj = std::make_shared<MdkObject>();
        obj->TypeName = type;
        obj->Arena = "HMO_1";
        return obj;
    }

    std::shared_ptr<Formats::ModelAnimation> NoAnimation(MdkObject*, const std::string&) { return nullptr; }
}

TEST_CASE("SnapshotTests.ObjectsComeBackAsTheyWere")
{
    auto controller = Alien("");
    auto leader = Alien("XG");
    auto follower = Alien("XS");
    leader->Position = Vector3(1.5f, -2.0f, 300.25f);
    leader->Health = 42;
    leader->Variables[2] = 7.5f;
    leader->GosubReturns.insert(leader->GosubReturns.end(), {10, 20});
    leader->GosubRestarts.insert(leader->GosubRestarts.end(), {5, 15});
    leader->AttachPoints = {1, 3};
    leader->DoorSounds = {"OPEN", "", "", "SHUT"};
    leader->RollingBasis = Matrix4x4::CreateRotationZ(0.5f);
    leader->MaxSpeed = std::numeric_limits<float>::infinity();
    follower->Leader = leader;
    follower->Linked = controller;

    Dictionary<std::string, std::shared_ptr<MdkObject>> fixedObjects{{ControllerKey, controller}};
    Snapshot packer({leader, follower}, fixedObjects, NoAnimation);
    auto text = nlohmann::json::array({packer.Pack(*leader), packer.Pack(*follower)}).dump();

    // Into new objects, as a load creates them.
    auto leader2 = Alien("XG");
    auto follower2 = Alien("XS");
    Snapshot unpacker({leader2, follower2}, fixedObjects, NoAnimation);
    auto data = nlohmann::json::parse(text);
    unpacker.Unpack(*leader2, data[0]);
    unpacker.Unpack(*follower2, data[1]);

    CHECK(leader2->Position == leader->Position);
    CHECK(leader2->Health == 42);
    CHECK(leader2->Variables[2] == 7.5f);
    CHECK(leader2->GosubReturns == std::vector<int>{10, 20});
    CHECK(leader2->AttachPoints == MdkObject::PointPair{1, 3});
    CHECK(leader2->DoorSounds[3] == "SHUT");
    CHECK(leader2->RollingBasis == leader->RollingBasis);
    CHECK(leader2->MaxSpeed == std::numeric_limits<float>::infinity());
    CHECK(follower2->Leader == leader2);
    CHECK(follower2->Linked == controller);
    CHECK(nlohmann::json::array({unpacker.Pack(*leader2), unpacker.Pack(*follower2)}).dump() == text);
}

// A damaged or crafted save: arrays the scripts index keep their length, the call stacks theirs, and a vector
// cut short is an error, not a read past its end.
TEST_CASE("SnapshotTests.DamagedObjectsStayInBounds")
{
    Snapshot unpacker({}, {}, NoAnimation);
    auto obj = Alien("XG");
    const auto calls = nlohmann::json(std::vector<int>(100, 1));
    unpacker.Unpack(*obj, {{"Variables", {0}}, {"LevelTimers", nlohmann::json::array()}, {"PathSpeeds", {1}}, {"RopePoints", nullptr},
        {"DoorAnimations", {1}}, {"DoorSounds", {"A"}}, {"Labels", nlohmann::json::array()}, {"GosubReturns", calls},
        {"GosubRestarts", {7}}, {"AnimationFrame", 1000}, {"AnimationTime", -5}, {"WeakPrefixLength", -5},
        {"PartHealth", {5, 5}}, {"PartMaxHealth", {5}}});

    const MdkObject whole;
    CHECK(obj->Variables.size() == whole.Variables.size());
    CHECK(obj->LevelTimers.size() == whole.LevelTimers.size());
    CHECK(obj->PathSpeeds.size() == whole.PathSpeeds.size());
    CHECK(obj->RopePoints.size() == whole.RopePoints.size());
    CHECK(obj->DoorAnimations.size() == whole.DoorAnimations.size());
    CHECK(obj->DoorSounds.size() == whole.DoorSounds.size());
    CHECK(obj->Labels.size() == whole.Labels.size());
    CHECK(obj->GosubReturns == std::vector<int>{1});
    CHECK(obj->GosubRestarts == std::vector<int>{7});
    CHECK(obj->AnimationFrame == 0);
    CHECK(obj->AnimationTime == 0.f);
    CHECK(obj->WeakPrefixLength == 0);
    CHECK(obj->PartMaxHealth.size() == obj->PartHealth.size());

    unpacker.Unpack(*obj, {{"GosubReturns", calls}, {"GosubRestarts", calls}});
    CHECK(obj->GosubReturns.size() < obj->LevelTimers.size());

    CHECK_THROWS(unpacker.Unpack(*obj, {{"Position", {1}}}));
    CHECK_THROWS(unpacker.Unpack(*obj, {{"RollingBasis", {1, 2, 3}}}));
    CHECK_THROWS(unpacker.Unpack(*obj, {{"AttachPoints", {1}}}));
}

TEST_CASE("SnapshotTests.HashIsStable")
{
    CHECK(Snapshot::Hash("{\"a\":1}") == Snapshot::Hash("{\"a\":1}"));
    CHECK(Snapshot::Hash("{\"a\":1}") != Snapshot::Hash("{\"a\":2}"));
}
