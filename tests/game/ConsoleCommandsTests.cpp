#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <doctest.h>

#include "core/DotNet.h"
#include "core/Numerics.h"
#include "engine/render/Renderer.h"
#include "game/dev_tools/CommandRegistry.h"
#include "game/dev_tools/ConsoleCommands.h"
#include "game/dev_tools/EngineCommands.h"
#include "game/dev_tools/ICommandTarget.h"
#include "game/dev_tools/KeyCommands.h"
#include "game/flow/Settings.h"
#include "game/kurt/Inventory.h"
#include "game/mods/ModReport.h"

using namespace Mdk;
using namespace Mdk::Engine::Render;
using namespace Mdk::Game::DevTools;
using Mdk::Game::Flow::Graphics;
using Mdk::Game::Kurt::Difficulty;
using Mdk::Game::Mods::ModReport;

// The console's commands: their arguments reach the game and the level (fakes here).

namespace
{
    bool Contains(const std::vector<std::string>& list, const std::string& item)
    {
        return std::find(list.begin(), list.end(), item) != list.end();
    }

    class FakeLevel : public ILevelTarget
    {
    public:
        std::optional<std::pair<std::string, std::optional<Vector3>>> Teleported;
        int Health = 0;
        Difficulty Difficulty{};
        Switch God{};
        Switch Noclip{};
        Switch OneHit{};
        std::optional<std::string> Saved;
        std::vector<std::string> Given;

        const ModReport& Mods() const override { return _mods; }

        Placement Where() override { return Placement{3, "ARENA_1", Vector3(-4.f, 0.5f, 195.f), 90.f}; }

        bool Teleport(const std::string& arena, std::optional<Vector3> point) override
        {
            Teleported = std::make_pair(arena, point);
            return true;
        }

        void SetGod(Switch god) override { God = god; }

        void SetNoclip(Switch noclip) override { Noclip = noclip; }

        void SetOneHit(Switch oneHit) override { OneHit = oneHit; }

        bool Give(const std::string& pickup) override
        {
            Given.push_back(pickup);
            return true;
        }

        void SetHealth(int health) override { Health = health; }

        int KillEnemies() override { return 2; }

        bool Save(const std::string& slot) override
        {
            Saved = slot;
            return true;
        }

        void SetDifficulty(Game::Kurt::Difficulty difficulty) override { Difficulty = difficulty; }

        std::optional<std::string> Snapshot() override { return "{}"; }

    private:
        ModReport _mods{1, {"WALL"}, {"GRUNT"}, {"DOOR"}};
    };

    // The game: the session's switches reach the level, when there's one.
    class FakeGame : public ICommandTarget
    {
    public:
        explicit FakeGame(std::shared_ptr<FakeLevel> level) : CurrentLevel(std::move(level)) {}

        // C#'s settable Level property.
        std::shared_ptr<ILevelTarget> CurrentLevel;
        std::optional<std::pair<int, std::string>> Mapped;
        Difficulty Difficulty{};
        Graphics Look{};
        AntiAliasing AntiAliasing{};
        float Scale = 1.f;
        int Overlays = 0;
        bool Quitted = false;

        std::shared_ptr<ILevelTarget> Level() override { return CurrentLevel; }

        bool Map(int number, const std::string& arena) override
        {
            if (number > 8)
            {
                return false;
            }

            Mapped = std::make_pair(number, arena);
            return true;
        }

        bool Load(const std::string&) override { return false; }

        Switch ToggleGod() override
        {
            _god = _god == Switch::On ? Switch::Off : Switch::On;
            if (CurrentLevel)
            {
                CurrentLevel->SetGod(_god);
            }

            return _god;
        }

        Switch ToggleNoclip() override
        {
            _noclip = _noclip == Switch::On ? Switch::Off : Switch::On;
            if (CurrentLevel)
            {
                CurrentLevel->SetNoclip(_noclip);
            }

            return _noclip;
        }

        Switch ToggleOneHit() override
        {
            _oneHit = _oneHit == Switch::On ? Switch::Off : Switch::On;
            if (CurrentLevel)
            {
                CurrentLevel->SetOneHit(_oneHit);
            }

            return _oneHit;
        }

        void SetDifficulty(Game::Kurt::Difficulty difficulty) override
        {
            Difficulty = difficulty;
            if (CurrentLevel)
            {
                CurrentLevel->SetDifficulty(difficulty);
            }
        }

        bool SetLook(Graphics look) override
        {
            Look = look;
            return CurrentLevel != nullptr;
        }

        void SetAntiAliasing(Engine::Render::AntiAliasing antiAliasing) override { AntiAliasing = antiAliasing; }

        Stereo Stereo{};
        std::optional<float> StereoSeparation;
        std::optional<float> StereoConvergence;

        void SetStereo(Engine::Render::Stereo stereo, std::optional<float> separation, std::optional<float> convergence) override
        {
            Stereo = stereo;
            StereoSeparation = separation;
            StereoConvergence = convergence;
        }

        void SetTimeScale(float scale) override { Scale = scale; }

        int FpsToggles = 0;
        int Applied = 0;
        Game::Flow::Settings Stored;
        EffectQuality SceneQuality = EffectQuality::Full;
        SceneStyle SceneStyleSet = SceneStyle::Normal;
        GlyphColour Glyphs = GlyphColour::Source;
        std::string Shot;

        Game::Flow::Settings& Settings() override { return Stored; }

        void ApplySettings() override { Applied++; }

        EffectQuality Quality() override { return SceneQuality; }

        void SetQuality(EffectQuality quality) override { SceneQuality = quality; }

        void SetStyle(SceneStyle style, GlyphColour colour) override
        {
            SceneStyleSet = style;
            Glyphs = colour;
        }

        std::optional<std::string> Screenshot(const std::string& path) override
        {
            Shot = path;
            return Str::StartsWith(path, "Q:") ? std::nullopt : std::optional<std::string>("/shots/" + path);
        }

        std::string ActionOf(const std::string& control) override { return control == "F9" ? "QuickLoad" : ""; }

        SceneStyle Style() override { return SceneStyleSet; }

        SceneView View() override { return ViewSet; }

        float TimeScale() const override { return Scale; }

        std::string Stats() override { return "stats"; }

        std::string Version() override { return "version"; }

        std::optional<DebugLevel> Debug;
        Engine::Render::SceneView ViewSet = Engine::Render::SceneView::Normal;

        Switch SetFps(std::optional<Switch> value) override
        {
            FpsToggles++;
            return value.value_or(Switch::On);
        }

        DebugLevel SetDebug(std::optional<DebugLevel> level) override
        {
            Debug = level;
            return level.value_or(DebugLevel::Text);
        }

        void SetView(Engine::Render::SceneView view) override { ViewSet = view; }

        void Quit() override { Quitted = true; }

        std::vector<std::string> ModList() override { return {"Clean walls (walls) on, priority 0"}; }

    private:
        Switch _god{};
        Switch _noclip{};
        Switch _oneHit{};
    };
}

// C#'s test class: a fresh fake level, game and registry per test.
struct ConsoleCommandsTests
{
    std::shared_ptr<FakeLevel> _level = std::make_shared<FakeLevel>();
    FakeGame _game{_level};
    CommandRegistry _registry;

    ConsoleCommandsTests()
    {
        ConsoleCommands::Register(_registry, _game);
        EngineCommands::Register(_registry, _game);
    }

    std::string Run(const std::string& line) { return Str::Join("\n", _registry.Run(line)); }
};

TEST_CASE_FIXTURE(ConsoleCommandsTests, "ConsoleCommandsTests.PosPrintsCommandLineOptions")
{
    auto text = Run("pos");
    CHECK(Str::Contains(text, "--level=3 --at=-4.00,0.50,195.00,90"));
    CHECK(Str::Contains(text, "--teleport=ARENA_1,-4.00,0.50,195.00"));
    CHECK(Str::Contains(text, "--console=\"tp ARENA_1 -4.00 0.50 195.00\""));
}

TEST_CASE("ConsoleCommandsTests.TeleportTakesAnArenaOrAPoint")
{
    struct Row
    {
        const char* Line;
        const char* Arena;
        std::optional<std::string> Point;
    };

    const Row rows[] = {
        {"tp ARENA_2", "ARENA_2", std::nullopt},
        {"teleport 1 2 3", "", "1 2 3"},
        {"tp 1,2,3", "", "1 2 3"},
        {"tp ARENA_2,1,2,3", "ARENA_2", "1 2 3"},
    };

    for (const auto& row : rows)
    {
        CAPTURE(row.Line);
        ConsoleCommandsTests t;
        t.Run(row.Line);
        REQUIRE(t._level->Teleported.has_value());
        CHECK(std::string(row.Arena) == t._level->Teleported->first);

        std::optional<std::string> point;
        if (auto p = t._level->Teleported->second)
        {
            point = Str::FromFloat(p->X) + " " + Str::FromFloat(p->Y) + " " + Str::FromFloat(p->Z);
        }

        CHECK(row.Point == point);
    }
}

TEST_CASE_FIXTURE(ConsoleCommandsTests, "ConsoleCommandsTests.BadArgumentsShowTheUsage")
{
    CHECK(Str::StartsWith(Run("health lots"), "Usage: health"));
    CHECK(Str::StartsWith(Run("tp 1 2"), "Usage: tp"));
    CHECK(Str::StartsWith(Run("map"), "Usage: map"));
    CHECK(Str::StartsWith(Run("difficulty insane"), "Usage: difficulty"));
    CHECK_FALSE(_level->Teleported.has_value());
}

TEST_CASE_FIXTURE(ConsoleCommandsTests, "ConsoleCommandsTests.MapTakesALevelAndAnArena")
{
    Run("map 6 ARENA_3");
    CHECK(_game.Mapped == std::make_pair(6, std::string("ARENA_3")));
    Run("map 4");
    CHECK(_game.Mapped == std::make_pair(4, std::string("")));
    CHECK(Str::StartsWith(Run("map 9"), "No level 9"));
}

TEST_CASE_FIXTURE(ConsoleCommandsTests, "ConsoleCommandsTests.TogglesAndSettings")
{
    CHECK("god on" == Run("god"));
    CHECK(Switch::On == _level->God);
    CHECK("god off" == Run("god"));
    CHECK("noclip on" == Run("noclip"));
    CHECK(Switch::On == _level->Noclip);
    Run("health 50");
    CHECK(50 == _level->Health);
    Run("difficulty hard");
    CHECK(Difficulty::Hard == _game.Difficulty);
    CHECK(Difficulty::Hard == _level->Difficulty);
    CHECK("look enhanced" == Run("look enhanced"));
    CHECK(Graphics::Enhanced == _game.Look);
    Run("aa 4x");
    CHECK(AntiAliasing::X4 == _game.AntiAliasing);
    CHECK("stereo intr" == Run("stereo intr"));
    CHECK(Stereo::InterlacedReversed == _game.Stereo);
    CHECK("stereo tabr" == Run("stereo tabr"));
    CHECK(Stereo::TabReversed == _game.Stereo);
    CHECK("stereo tab" == Run("stereo tab"));
    CHECK(Stereo::Tab == _game.Stereo);
    Run("stereo sbs 0.5 6");
    CHECK(std::make_tuple(Stereo::Sbs, std::optional<float>(0.5f), std::optional<float>(6.f))
        == std::make_tuple(_game.Stereo, _game.StereoSeparation, _game.StereoConvergence));
    CHECK(Str::StartsWith(Run("stereo sideways"), "Usage"));
    Run("timescale 0.5");
    CHECK(0.5f == _game.Scale);
    CHECK(Str::StartsWith(Run("timescale -1"), "Usage"));
    Run("fps");
    CHECK(1 == _game.FpsToggles);
    Run("quit");
    CHECK(_game.Quitted);
}

TEST_CASE_FIXTURE(ConsoleCommandsTests, "ConsoleCommandsTests.DebugTakesALevelOrToggles")
{
    CHECK("debug 1" == Run("debug 1"));
    CHECK(std::optional(DebugLevel::Text) == _game.Debug);
    CHECK("debug off" == Run("debug off"));
    CHECK(std::optional(DebugLevel::Off) == _game.Debug);
    CHECK("debug 1" == Run("debug"));
    CHECK_FALSE(_game.Debug.has_value());
    CHECK("debug 3" == Run("debug 3"));
    CHECK(std::optional(DebugLevel::World) == _game.Debug);
    CHECK("debug 1" == Run("debug on"));
    CHECK(Str::StartsWith(Run("debug 4"), "Usage"));
    CHECK(Str::StartsWith(Run("debug 1 2"), "Usage"));
}

// RetroEng's tools.
TEST_CASE_FIXTURE(ConsoleCommandsTests, "ConsoleCommandsTests.GraphsAndViewsAreRetroEngs")
{
    using Engine::Render::SceneView;

    CHECK(Str::StartsWith(Run("view sideways"), "Usage"));
    CHECK("view normal" == Run("view"));
    CHECK("debug 2" == Run("debug 2"));
    CHECK("view flat wireframe" == Run("view Flat Wireframe"));
    CHECK((SceneView::Flat | SceneView::Wireframe) == _game.ViewSet);
    CHECK("view normal" == Run("view normal"));
    CHECK(SceneView::Normal == _game.ViewSet);
}

// SkyNET's spelling of "view" and "style".
TEST_CASE_FIXTURE(ConsoleCommandsTests, "ConsoleCommandsTests.RendererSetsViewsAndStyles")
{
    using Engine::Render::SceneView;

    CHECK("view flat wireframe" == Run("renderer view Flat|Wireframe"));
    CHECK((SceneView::Flat | SceneView::Wireframe) == _game.ViewSet);
    CHECK("view unlit" == Run("render view unlit"));
    CHECK(SceneView::Unlit == _game.ViewSet);
    CHECK("view unlit" == Run("renderer view"));

    // The lit scene under its edges, not the edges alone.
    CHECK("view normal wireframe" == Run("renderer view normal|wireframe"));
    CHECK(Has(_game.ViewSet, SceneView::Normal));
    CHECK(Has(_game.ViewSet, SceneView::Wireframe));
    CHECK("view normal wireframe" == Run("view"));
    Run("renderer view wireframe");
    CHECK(!Has(_game.ViewSet, SceneView::Normal));
    CHECK("view wireframe" == Run("view"));
    Run("renderer view unlit");

    CHECK("style ascii green" == Run("renderer ascii green"));
    CHECK(SceneStyle::Ascii == _game.SceneStyleSet);
    CHECK("style ascii\nview unlit" == Run("renderer"));

    CHECK(Str::StartsWith(Run("renderer sideways"), "Usage: renderer"));
    CHECK(Str::StartsWith(Run("renderer view flat|"), "Usage"));
    CHECK(Str::StartsWith(Run("renderer view |"), "Usage"));
    CHECK(SceneView::Unlit == _game.ViewSet);
}

TEST_CASE_FIXTURE(ConsoleCommandsTests, "ConsoleCommandsTests.GiveTakesOneOrAll")
{
    Run("give sw_hbomb");
    CHECK(std::vector<std::string>{"SW_HBOMB"} == _level->Given);
    Run("give all");
    CHECK(Contains(_level->Given, "SW_GATT"));
    CHECK(Contains(_level->Given, "SW_H150"));
    CHECK(Str::StartsWith(Run("give apple"), "Not a pickup"));
}

TEST_CASE_FIXTURE(ConsoleCommandsTests, "ConsoleCommandsTests.KillSaveLoad")
{
    CHECK("Killed 2 enemies" == Run("kill"));
    Run("save 7");
    CHECK(std::optional<std::string>("7") == _level->Saved);
    CHECK(Str::StartsWith(Run("load nothing"), "No saved game"));
}

// Menus, the fall, the stream: the level's commands answer, the game's work.
TEST_CASE("ConsoleCommandsTests.LevelCommandsNeedALevel")
{
    const char* lines[] = {"pos", "tp ARENA_2", "give all", "health 50", "kill", "save 7"};
    for (const auto* line : lines)
    {
        CAPTURE(line);
        ConsoleCommandsTests t;
        t._game.CurrentLevel = nullptr;
        CHECK("Not in a level" == t.Run(line));
        CHECK_FALSE(t._level->Teleported.has_value());
        CHECK(t._level->Given.empty());
    }
}

TEST_CASE_FIXTURE(ConsoleCommandsTests, "ConsoleCommandsTests.GameCommandsWorkOutsideALevel")
{
    _game.CurrentLevel = nullptr;
    Run("map 6");
    CHECK(_game.Mapped == std::make_pair(6, std::string("")));
    Run("difficulty easy");
    CHECK(Difficulty::Easy == _game.Difficulty);
    CHECK("look enhanced from the next level" == Run("look enhanced"));
    Run("timescale 2");
    CHECK(2.f == _game.Scale);
    Run("fps");
    CHECK(1 == _game.FpsToggles);

    // God and noclip are the session's: they hold from the next level.
    CHECK("god on from the next level" == Run("god"));
    CHECK("noclip on from the next level" == Run("noclip"));
    CHECK("onehit on from the next level" == Run("onehit"));
    CHECK(Switch::Off == _level->God);
}

TEST_CASE_FIXTURE(ConsoleCommandsTests, "ConsoleCommandsTests.OneHitTogglesInTheLevel")
{
    CHECK("onehit on" == Run("onehit"));
    CHECK(Switch::On == _level->OneHit);
    CHECK("onehit off" == Run("onehit"));
    CHECK(Switch::Off == _level->OneHit);
}

// The mods found, then what the level replaced (outside a level: the list only).
TEST_CASE_FIXTURE(ConsoleCommandsTests, "ConsoleCommandsTests.ModsListsWhatTheLevelTook")
{
    CHECK("Clean walls (walls) on, priority 0\nmods 1: 1 images, 1 models, 1 sounds\nimages: WALL\nmodels: GRUNT\nsounds: DOOR" == Run("mods"));

    _game.CurrentLevel = nullptr;
    CHECK("Clean walls (walls) on, priority 0" == Run("mods"));
}

TEST_CASE("ConsoleCommandsTests.EngineSettingsAreSetAppliedAndRead")
{
    FakeGame game(nullptr);
    CommandRegistry registry;
    EngineCommands::Register(registry, game);
    using Lines = std::vector<std::string>;

    CHECK(Lines{"vsync adaptive"} == registry.Run("vsync ADAPTIVE"));
    CHECK(VSync::Adaptive == game.Stored.VSync);
    CHECK(Lines{"fpslimit 120"} == registry.Run("fpslimit 120"));
    CHECK(Lines{"quality full (no effect in the original look)"} == registry.Run("quality"));
    CHECK(Lines{"effects shadows all, lights on, relief on, occlusion on, haze on (no effect in the original look)"} == registry.Run("effects"));
    CHECK(Lines{"effects shadows sun, lights on, relief on, occlusion on, haze on (no effect in the original look)"} == registry.Run("effects shadows sun"));
    CHECK(Lines{"effects shadows sun, lights on, relief on, occlusion off, haze on (no effect in the original look)"} == registry.Run("effects occlusion off"));
    CHECK(Lines{"scale auto"} == registry.Run("scale auto"));
    CHECK(Renderer::AutoScale == game.Stored.RenderScale);
    CHECK(Lines{"gamma 1.2"} == registry.Run("gamma 1.2"));
    CHECK(Lines{"volume music 30"} == registry.Run("volume music 30"));
    CHECK(30 == game.Stored.MusicVolume);
    CHECK(7 == game.Applied);

    // Alone: the value, nothing applied.
    CHECK(Lines{"vsync adaptive", "fpslimit 120", "volume music 30"} == registry.Run("vsync;fpslimit;volume music"));
    CHECK(7 == game.Applied);

    for (const auto* bad : {"effects sun", "effects shadows on", "effects lights all", "effects glow on", "vsync 2", "fpslimit 75", "scale 33", "gamma nan", "gamma 99", "volume music 101", "volume bass", "quality best"})
    {
        CAPTURE(bad);
        CHECK(Str::StartsWith(registry.Run(bad)[0], "Usage: "));
    }

    CHECK(7 == game.Applied);
    registry.Run("quality mobile");
    CHECK(EffectQuality::Mobile == game.SceneQuality);
    registry.Run("screenshot shot");
    CHECK("shot.bmp" == game.Shot);
    CHECK(Lines{"Saving /shots/a.bmp"} == registry.Run("screenshot a.bmp"));
    CHECK(Lines{"Can't save Q:/x/a.bmp"} == registry.Run("screenshot Q:/x/a.bmp"));
    CHECK(Str::StartsWith(registry.Run("screenshot a.png")[0], "Usage: "));
    registry.Run("vsync on");
    CHECK(Lines{"fpslimit 60 (no effect: vsync is on)"} == registry.Run("fpslimit 60"));
}

TEST_CASE("ConsoleCommandsTests.StyleTakesAColourForAsciiOnly")
{
    FakeGame game(nullptr);
    CommandRegistry registry;
    EngineCommands::Register(registry, game);

    CHECK(Str::StartsWith(registry.Run("style engraving green")[0], "Usage: "));
    CHECK(std::vector<std::string>{"style normal"} == registry.Run("style"));
    registry.Run("style ascii green");
    CHECK(SceneStyle::Ascii == game.SceneStyleSet);
    CHECK(GlyphColour::Green == game.Glyphs);
}

TEST_CASE("ConsoleCommandsTests.KeysRunConsoleLines")
{
    FakeGame game(nullptr);
    CommandRegistry registry;
    KeyCommands::Register(registry, game);
    ConsoleCommands::Register(registry, game);
    using Lines = std::vector<std::string>;

    CHECK(Lines{"F5: god; pos"} == registry.Run("bind f5 \"god; pos\""));
    CHECK(Lines{"Left mouse: kill"} == registry.Run("bind \"left mouse\" kill"));
    CHECK(Lines{"F5: god; pos"} == registry.Run("bind F5"));
    CHECK(Lines{"F9: pos (and the game's QuickLoad)"} == registry.Run("bind f9 pos"));
    CHECK(Lines{"F9 unbound"} == registry.Run("unbind f9"));
    CHECK(Lines{"Unknown command: mouse"} == registry.Run("bind left mouse pos"));
    CHECK(Lines{"No key nokey"} == registry.Run("unbind nokey"));
    CHECK(Lines{"No key nokey"} == registry.Run("bind nokey god"));
    CHECK(Lines{"` is taken"} == registry.Run("bind ` god"));
    CHECK(Lines{"Mouse 8: fps"} == registry.Run("bind \"mouse 8\" fps"));

    // Kept in the settings file.
    auto kept = Game::Flow::Settings::Parse(game.Stored.Format());
    CHECK(game.Stored.KeyLines == kept.KeyLines);

    // Edited by hand: names in any case, the taken and unknown keys left out.
    auto edited = Game::Flow::Settings::Parse("key_line=f5: god\nkey_line=Escape: quit\nkey_line=nokey: god\nkey_line=F6");
    CHECK(std::map<std::string, std::string>{{"F5", "god"}} == edited.KeyLines);

    CHECK(Lines{"Left mouse unbound"} == registry.Run("unbind left mouse"));
    CHECK(Lines{"F5: god; pos", "Mouse 8: fps"} == registry.Run("bindlist"));
    CHECK(Lines{"2 keys unbound"} == registry.Run("unbindall"));
    CHECK(game.Stored.KeyLines.empty());
}
