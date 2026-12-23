#include <chrono>
#include <thread>

#include <doctest.h>

#include "core/DotNet.h"
#include "engine/diagnostics/Profiler.h"
#include "game/Asserts.h"

using namespace Mdk;
using namespace Mdk::Engine::Diagnostics;

// The debug overlay's timings: sections of a frame, averaged over frames.

TEST_CASE("ProfilerTests.SectionsAddUpWithinAFrame")
{
    Profiler profiler;
    long long ticks = StopwatchFrequency / 1000;
    profiler.Add(Section::Scripts, ticks);
    profiler.Add(Section::Scripts, ticks);
    profiler.EndFrame();

    // The first frame sets the average.
    CHECK_PRECISION(2.0f, profiler.Milliseconds(Section::Scripts), 3);
    CHECK(profiler.Milliseconds(Section::Render) == 0.0f);
}

TEST_CASE("ProfilerTests.MeasureTimesItsScope")
{
    Profiler profiler;
    {
        auto measure = profiler.Measure(Section::Render);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    profiler.EndFrame();
    CHECK(profiler.Milliseconds(Section::Render) >= 4.0f);
}

// Only the last second counts: old frames drop out, the longest one is found.
TEST_CASE("ProfilerTests.FrameTimesSumTheLastSecond")
{
    FrameTimes times;
    CHECK(0.f == times.Summary().FramesPerSecond);
    times.Add(500.f);
    for (auto i = 0; i < 99; i++)
    {
        times.Add(10.f);
    }

    CHECK(500.f != times.Summary().Longest);
    times.Add(20.f);
    auto summary = times.Summary();
    CHECK_PRECISION(20.0f, summary.Longest, 3);
    CHECK_PRECISION(99.0f, summary.FramesPerSecond, 1);
    CHECK_PRECISION(10.1f, summary.Average, 1);

    // One frame longer than a second still counts.
    times.Add(2000.f);
    CHECK_PRECISION(0.5f, times.Summary().FramesPerSecond, 3);
}
