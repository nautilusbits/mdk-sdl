#include <doctest.h>

#include "engine/diagnostics/Profiler.h"
#include "engine/render/Renderer.h"
#include "game/dev_tools/DevSession.h"
#include "game/dev_tools/EnemyTags.h"
#include "game/dev_tools/OverlayText.h"
#include "game/objects/MdkObject.h"

#include <algorithm>
#include <string>
#include <vector>

using namespace Mdk;
using namespace Mdk::Engine::Diagnostics;
using namespace Mdk::Engine::Render;
using namespace Mdk::Game::DevTools;
using Mdk::Game::Objects::MdkObject;

// The debug overlay's text.
namespace
{
    constexpr long long Megabyte = 1024 * 1024;

    std::string Join(const std::vector<DebugLine>& lines)
    {
        std::string text;
        for (const auto& line : lines)
        {
            text += line.Text + "\n";
        }

        return text;
    }

    bool Contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

    OverlaySample Sample()
    {
        OverlaySample sample;
        sample.Frames = {60.f, 16.67f, 18.2f};
        sample.Render = {120, 4500};
        sample.Figures.Scene = {100, 4000};
        sample.Figures.Textures = 300;
        sample.Figures.TextureBytes = 12 * Megabyte;
        sample.Memory.WorkingSet = 80 * Megabyte;
        sample.System = {"GPU X, Vulkan", "window 1280x960"};
        sample.Screen = {"main menu"};
        return sample;
    }

    std::shared_ptr<MdkObject> Enemy(Vector3 position, int instance)
    {
        auto enemy = std::make_shared<MdkObject>();
        enemy->TypeName = "XG";
        enemy->InstanceId = instance;
        enemy->Position = position;
        enemy->Health = 40;
        enemy->MaxHealth = 50;
        return enemy;
    }

    std::vector<EnemyTag> TagsOf(const std::vector<std::shared_ptr<MdkObject>>& objects)
    {
        const EnemyTags::Sight sight{Vector3::Zero(), Vector3(1.f, 0.f, 0.f), Vector3(5.f, 6.f, 7.f)};
        return EnemyTags::Of(objects, sight, [](const MdkObject&) { return Game::Objects::ObjectView::Cost{3, 812}; });
    }
}

TEST_CASE("OverlayTests.TableShowsFramesRendererAndMemory")
{
    auto text = Join(OverlayText::Lines(Sample()));
    CHECK(Contains(text, "16.7 ms avg"));
    CHECK(Contains(text, "18.2 ms max"));
    CHECK(Contains(text, "draws    120  triangles      4500"));
    CHECK(Contains(text, "scene  100/   4000"));
    CHECK(Contains(text, "working set   80.0 MB"));
    CHECK(Contains(text, "GPU textures   300    12.0 MB"));
}

// The GPU heads the table, the display follows the figures, the screen's lines come last.
TEST_CASE("OverlayTests.TableOrder")
{
    auto lines = OverlayText::Lines(Sample());
    CHECK(lines.front() == DebugLine{"GPU X, Vulkan", DebugTone::Dim});
    CHECK(lines[1].Text.starts_with("FPS"));
    CHECK(Contains(lines[lines.size() - 2].Text, "window 1280x960"));
    CHECK(lines.back().Text == "main menu");
}

// Nothing moves: a zone that starts running, or a value that grows, keeps every line's length.
TEST_CASE("OverlayTests.TableKeepsItsShape")
{
    auto idle = OverlayText::Lines(Sample());
    auto busy = Sample();
    busy.Zones = {{"Scripts", 12.5f, 2, false}, {"Mix", 0.3f, 4, true}, {"Post", 123456.f, 1, false}};
    busy.Render.Triangles = 1234567;
    auto lines = OverlayText::Lines(busy);
    REQUIRE(idle.size() == lines.size());
    for (size_t i = 0; i < lines.size(); i++)
    {
        CHECK(idle[i].Text.size() == lines[i].Text.size());
    }

    CHECK(Contains(Join(lines), "Scripts              12.50   2"));
    CHECK(Contains(Join(lines), "Mix                   0.30   4*"));
}

// A zone nobody listed still shows, under the known ones.
TEST_CASE("OverlayTests.UnknownZonesFollow")
{
    auto sample = Sample();
    auto rows = OverlayText::Lines(sample).size();
    sample.Zones = {{"New zone", 1.f, 1, false}};
    auto lines = OverlayText::Lines(sample);
    CHECK(rows + 1 == lines.size());
    CHECK(Contains(Join(lines), "New zone"));
}

TEST_CASE("OverlayTests.FpsIsOneLine")
{
    CHECK("  60 FPS   16.7 ms    120 draws      4500 triangles    80.0 MB GPU"
        == OverlayText::Fps(FrameSummary{60.f, 16.67f, 18.2f}, RenderStats{120, 4500}, 80 * Megabyte));
}

TEST_CASE("OverlayTests.LevelShowsKurtAndTheEnemies")
{
    LevelSample level{Placement{6, "ARENA_2", Vector3(1.f, -2.5f, 30.f), 270.f}};
    level.State = "Run";
    level.Health = 95;
    level.God = Switch::On;
    level.Objects = 42;
    level.Alive = 7;
    level.Kills = 3;
    level.Enemies = 10;
    auto lines = OverlayText::Level(level);
    REQUIRE(3 == lines.size());
    CHECK(Contains(lines[0], "arena ARENA_2"));
    CHECK(Contains(lines[0], "objects   42"));
    CHECK(Contains(lines[1], "alive   7  killed   3  of  10"));
    CHECK(Contains(lines[2], "1.00     -2.50     30.00  yaw  270  Run"));
    CHECK(Contains(lines[2], "health   95  god on   noclip off"));
}

// Off, then back to the level last shown.
TEST_CASE("OverlayTests.DebugTogglesTheLastLevel")
{
    DevSession session;
    CHECK(DebugLevel::Text == session.SetDebug(std::nullopt));
    CHECK(DebugLevel::World == session.SetDebug(DebugLevel::World));
    CHECK(DebugLevel::Off == session.SetDebug(std::nullopt));
    CHECK(DebugLevel::World == session.SetDebug(std::nullopt));
}

TEST_CASE("OverlayTests.EnemyTagNamesItAndItsWork")
{
    constexpr int Chase = 6;
    auto enemy = Enemy(Vector3(100.f, 0.f, 0.f), 1006);
    enemy->MoveCommand = Chase;
    auto tags = TagsOf({enemy});
    REQUIRE(1 == tags.size());
    auto text = Join(tags[0].Label.Lines);
    CHECK(Contains(text, "812 tri   3 draws"));
    CHECK(Contains(text, "XG_1006"));
    CHECK(Contains(text, "health   40/  50   100 u"));
    CHECK(Contains(text, "chase"));
    CHECK(std::optional(Vector3(5.f, 6.f, 7.f)) == tags[0].Goal);
    // Yaw 0 looks along +X.
    CHECK(tags[0].Look.X > tags[0].Middle.X);
}

// Nearest first and no more than fit; not the dead, the hidden, those behind nor things.
TEST_CASE("OverlayTests.EnemyTagsPickTheNearestAhead")
{
    std::vector<std::shared_ptr<MdkObject>> objects;
    for (int i = 0; i < 12; i++)
    {
        objects.push_back(Enemy(Vector3(200.f - 10.f * static_cast<float>(i), 0.f, 0.f), i));
    }

    objects[11]->Dead = true;
    objects[10]->Visible = false;
    objects[9]->Position.X = -5.f;
    objects[8]->TypeName = "DOOR";
    auto tags = TagsOf(objects);
    CHECK(EnemyTags::MaxTags == tags.size());
    CHECK(Contains(tags.front().Label.Lines[1].Text, "XG_7 "));
}
