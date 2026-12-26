#include <doctest.h>

#include "game/objects/MdkObject.h"

#include <atomic>
#include <limits>
#include <memory>
#include <thread>
#include <vector>

using namespace Mdk;
using namespace Mdk::Formats;
using namespace Mdk::Game::Objects;

// Found by flaky test runs: every object shares one part bounds cache, and test classes
// running in parallel corrupted it ("concurrent update was performed on this collection").
namespace
{
    constexpr int Threads = 8;
    constexpr int ObjectsPerThread = 2000;
}

// Objects of different models on many threads at once all get their bounds.
TEST_CASE("MdkObjectTests.PartBoundsAreThreadSafe")
{
    // doctest asserts aren't thread-safe: count the misses, check once.
    std::atomic<int> wrong = 0;
    std::vector<std::thread> threads;
    for (int t = 0; t < Threads; t++)
    {
        threads.emplace_back([&wrong]
        {
            for (int i = 0; i < ObjectsPerThread; i++)
            {
                auto part = std::make_shared<Model::Part>();
                part->Vertices = {Vector3::Zero(), Vector3(static_cast<float>(i))};
                auto model = std::make_shared<Model>();
                model->PartList = {part};

                auto object = std::make_shared<MdkObject>();
                object->Model = model;
                const auto& bounds = object->PartBounds();
                if (!bounds[0].has_value() || bounds[0]->Max != Vector3(static_cast<float>(i)))
                {
                    wrong++;
                }
            }
        });
    }

    for (auto& thread : threads)
    {
        thread.join();
    }

    CHECK(wrong == 0);
}

// A crafted save's rate or a file's speed below 0: the frame stays one of the animation's.
TEST_CASE("MdkObjectTests.WildAnimationStaysInBounds")
{
    auto animation = std::make_shared<ModelAnimation>();
    animation->FrameCount = 3;
    animation->RootMotion = {Vector3::Zero(), Vector3::Zero(), Vector3::Zero()};
    for (const auto rate : {-100.f, 1e30f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        CAPTURE(rate);
        MdkObject object;
        object.Animation = animation;
        object.AnimationEndFrame = 1000;
        object.Flags = MdkObject::FlagLoop;
        object.AnimationRate = rate;
        for (int i = 0; i < 5; i++)
        {
            object.AdvanceAnimation(0.1f);
            CHECK(object.AnimationFrame >= 0);
            CHECK(object.AnimationFrame < animation->FrameCount);
            CHECK(object.AnimationTime >= 0.f);
            CHECK(object.AnimationTime <= animation->FrameCount);
        }
    }
}

TEST_CASE("MdkObjectTests.NoReferencePointIsThePosition")
{
    MdkObject object;
    object.Position = Vector3(1.f, 2.f, 3.f);
    object.Model = std::make_shared<Model>();

    CHECK(object.ReferencePoint(-1) == object.Position);
    CHECK(object.ReferencePoint(0) == object.Position);
}
