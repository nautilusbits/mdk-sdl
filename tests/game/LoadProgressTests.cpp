#include <doctest.h>

#include "game/flow/LoadProgress.h"

#include <chrono>
#include <string>
#include <utility>
#include <vector>

using namespace Mdk;
using namespace Mdk::Game::Flow;

// The loading screen's bar: redrawn as the level loads, not on every step.

TEST_CASE("LoadProgressTests.RedrawsAtMostEveryTenthOfASecond")
{
    TimeSpan now = TimeSpan::zero();
    std::vector<float> drawn;
    LoadProgress progress([&](float done, const std::string&) { drawn.push_back(done); }, [&] { return now; });

    progress.Report(0.1f);
    now += std::chrono::milliseconds(50);
    progress.Report(0.2f);
    now += std::chrono::milliseconds(60);
    progress.Report(0.3f);

    CHECK(drawn == std::vector<float>{0.1f, 0.3f});
}

// What takes long is said at the last progress, and with the next until it's over.
TEST_CASE("LoadProgressTests.SaysWhatTakesLong")
{
    TimeSpan now = TimeSpan::zero();
    std::vector<std::pair<float, std::string>> drawn;
    LoadProgress progress([&](float done, const std::string& note) { drawn.emplace_back(done, note); }, [&] { return now; });

    for (const auto* note : {"Compressing: 1", "Compressing: 2", ""})
    {
        progress.Report(0.5f);
        now += std::chrono::milliseconds(200);
        progress.Note(note);
        now += std::chrono::milliseconds(200);
    }

    const std::vector<std::pair<float, std::string>> expected{
        {0.5f, ""}, {0.5f, "Compressing: 1"}, {0.5f, "Compressing: 1"}, {0.5f, "Compressing: 2"}, {0.5f, "Compressing: 2"}, {0.5f, ""}};
    CHECK(drawn == expected);
}
