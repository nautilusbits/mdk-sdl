#include "game/dev_tools/ConsoleCommands.h"

#include <algorithm>
#include <array>
#include <optional>

#include "core/DotNet.h"
#include "game/dev_tools/CommandRegistry.h"
#include "game/flow/Settings.h"
#include "game/kurt/Inventory.h"

namespace Mdk::Game::DevTools
{
    namespace
    {
        // C++ has no enum names: the names of the enums the console parses, by value.
        constexpr std::array<const char*, 3> DifficultyNames{"Easy", "Normal", "Hard"};
        constexpr std::array<const char*, 2> GraphicsNames{"Original", "Enhanced"};
        constexpr std::array<const char*, 2> SwitchNames{"Off", "On"};

        constexpr const char* DebugUsage = "debug [0|1|2|3|on|off]";
        constexpr const char* ViewUsage = "view [normal | flat, wireframe, unlit]";
        constexpr const char* RendererUsage =
            "renderer [normal|ascii|engraving] [source|green|amber] | renderer view [normal|flat|wireframe|unlit]";
        constexpr const char* ViewWord = "view";
        constexpr const char* StyleWord = "style";
        // Joins views in one word: "flat|wireframe".
        constexpr char ViewJoint = '|';

        // Enum.TryParse(ignoreCase: true) + Enum.IsDefined: a member's name or its number.
        template <typename TEnum, size_t N>
        bool TryParseEnum(const std::string& text, const std::array<const char*, N>& names, TEnum& value)
        {
            for (size_t i = 0; i < N; i++)
            {
                if (Str::EqualsIgnoreCase(text, names[i]))
                {
                    value = static_cast<TEnum>(i);
                    return true;
                }
            }

            int number = 0;
            if (!Str::TryParseInt(text, number) || number < 0 || number >= static_cast<int>(N))
            {
                return false;
            }

            value = static_cast<TEnum>(number);
            return true;
        }

        // Completes the first argument.
        std::function<std::vector<std::string>(size_t)> First(std::vector<std::string> words)
        {
            return [words = std::move(words)](size_t index) { return index == 0 ? words : std::vector<std::string>{}; };
        }
    }

    std::vector<std::string> ConsoleCommands::PickupWords()
    {
        std::vector<std::string> words(AllPickups.begin(), AllPickups.end());
        words.push_back(All);
        return words;
    }

    std::string ConsoleCommands::Fps(ICommandTarget& target, const Args& args)
    {
        auto value = Switch::Off;
        auto known = args.size() == 1 && TryParseEnum(args[0], SwitchNames, value);
        if (!known && !args.empty())
        {
            return Usage("fps [on|off]");
        }

        return std::format("fps {}", Name(target.SetFps(known ? std::optional<Switch>(value) : std::nullopt)));
    }

    std::string ConsoleCommands::Debug(ICommandTarget& target, const Args& args)
    {
        static const std::map<std::string, DebugLevel> Levels{{"0", DebugLevel::Off}, {"off", DebugLevel::Off}, {"1", DebugLevel::Text},
            {"on", DebugLevel::Text}, {"2", DebugLevel::Graphs}, {"3", DebugLevel::World}};
        std::optional<DebugLevel> level;
        if (!args.empty())
        {
            auto known = Levels.find(Str::ToLower(args[0]));
            if (args.size() != 1 || known == Levels.end())
            {
                return Usage(DebugUsage);
            }

            level = known->second;
        }

        auto shown = target.SetDebug(level);
        return shown == DebugLevel::Off ? "debug off" : std::format("debug {}", static_cast<int>(shown));
    }

    std::string ConsoleCommands::View(ICommandTarget& target, const Args& args)
    {
        using Engine::Render::SceneView;

        static const std::map<std::string, SceneView> Views{
            {"normal", SceneView::Normal}, {"flat", SceneView::Flat}, {"wireframe", SceneView::Wireframe}, {"unlit", SceneView::Unlit}};
        if (args.empty())
        {
            std::string shown;
            for (const auto& [name, value] : Views)
            {
                shown += Has(target.View(), value) ? " " + name : "";
            }

            return "view" + (shown.empty() ? " normal" : shown);
        }

        auto view = SceneView::Normal;
        auto words = Str::Split(Str::Join(" ", args), std::string{' ', ViewJoint});
        for (const auto& word : words)
        {
            auto found = Views.find(Str::ToLower(word));
            if (found == Views.end())
            {
                return Usage(ViewUsage);
            }

            view = view | found->second;
        }

        target.SetView(view);
        return std::format("view {}", Str::ToLower(Str::Join(" ", words)));
    }

    std::string ConsoleCommands::Render(const CommandRegistry& registry, const Args& args)
    {
        auto view = registry.Find(ViewWord);
        auto style = registry.Find(StyleWord);
        if (args.empty())
        {
            return std::format("{}\n{}", style->Run({}), view->Run({}));
        }

        auto isView = Str::EqualsIgnoreCase(args[0], ViewWord);
        auto output = isView ? view->Run({args.begin() + 1, args.end()}) : style->Run(args);
        return Str::StartsWith(output, "Usage") ? Usage(RendererUsage) : output;
    }

    const std::map<std::string, Engine::Render::AntiAliasing>& ConsoleCommands::AntiAliasings()
    {
        static const std::map<std::string, Engine::Render::AntiAliasing> antiAliasings{
            {"off", Engine::Render::AntiAliasing::Off},
            {"2x", Engine::Render::AntiAliasing::X2},
            {"4x", Engine::Render::AntiAliasing::X4},
        };
        return antiAliasings;
    }

    void ConsoleCommands::Register(CommandRegistry& registry, ICommandTarget& target)
    {
        auto* t = &target;
        registry.Add({"map", "map <level> [arena]", [t](const Args& args) { return Map(*t, args); }, std::nullopt,
            "plays a level, from a floor of the arena"});
        registry.Add({"teleport", "teleport <x y z | arena [x y z]>",
            [t](const Args& args) { return InLevel(*t, [&](ILevelTarget& level) { return Teleport(level, args); }); },
            std::vector<std::string>{"tp"},
            "moves Kurt"});
        registry.Add({"pos", "pos", [t](const Args&) { return InLevel(*t, [](ILevelTarget& level) { return Pos(level.Where()); }); }, std::nullopt,
            "where Kurt is, and the options that start there"});
        registry.Add({"noclip", "noclip", [t](const Args&) { return Session(*t, "noclip", t->ToggleNoclip()); }, std::nullopt,
            "flies through everything"});
        registry.Add({"god", "god", [t](const Args&) { return Session(*t, "god", t->ToggleGod()); }, std::nullopt,
            "no damage"});
        registry.Add({"onehit", "onehit", [t](const Args&) { return Session(*t, "onehit", t->ToggleOneHit()); }, std::nullopt,
            "enemies die in one hit"});
        registry.Add({"give", "give <all | SW_...>",
            [t](const Args& args) { return InLevel(*t, [&](ILevelTarget& level) { return Give(level, args); }); }, std::nullopt,
            "pickups", [](size_t) { return PickupWords(); }});
        registry.Add({"health", "health <n>",
            [t](const Args& args) { return InLevel(*t, [&](ILevelTarget& level) { return Health(level, args); }); }, std::nullopt,
            "Kurt's health"});
        registry.Add({"kill", "kill",
            [t](const Args&) { return InLevel(*t, [](ILevelTarget& level) { return std::format("Killed {} enemies", level.KillEnemies()); }); },
            std::nullopt,
            "kills the enemies of Kurt's arena"});
        registry.Add({"save", "save <slot>",
            [t](const Args& args) { return InLevel(*t, [&](ILevelTarget& level) { return Save(level, args); }); }, std::nullopt,
            "a full save, as F2"});
        registry.Add({"load", "load <slot>", [t](const Args& args) { return Load(*t, args); }, std::nullopt,
            "a saved game"});
        registry.Add({"difficulty", "difficulty [easy|normal|hard]", [t](const Args& args) { return SetDifficulty(*t, args); }, std::nullopt,
            "the difficulty (saved)", First({"easy", "normal", "hard"})});
        registry.Add({"look", "look [original|enhanced]", [t](const Args& args) { return Look(*t, args); }, std::nullopt,
            "the look (saved); reloads the level", First({"original", "enhanced"})});
        registry.Add({"aa", "aa [off|2x|4x]", [t](const Args& args) { return AntiAlias(*t, args); }, std::nullopt,
            "antialiasing (saved)", First({"off", "2x", "4x"})});
        registry.Add({"stereo", "stereo <off|sbs|sbsfull|crossview|int|intr|tab|tabr|vr> [separation] [convergence]",
            [t](const Args& args) { return Stereo(*t, args); }, std::nullopt,
            "the two eyes in one frame (saved)",
            First({"off", "sbs", "sbsfull", "crossview", "int", "intr", "tab", "tabr", "vr"})});
        registry.Add({"timescale", "timescale [x]", [t](const Args& args) { return TimeScale(*t, args); }, std::nullopt,
            "game time faster or slower"});
        registry.Add({"fps", "fps [on|off]", [t](const Args& args) { return Fps(*t, args); }, std::nullopt,
            "the FPS line, as F3 (saved); the debug overlay takes its place", First({"on", "off"})});
        registry.Add({"debug", DebugUsage, [t](const Args& args) { return Debug(*t, args); }, std::nullopt,
            "the debug overlay: 1 the table, 2 and graphs, 3 and labels at the enemies, 0 off", First({"0", "1", "2", "3", "on", "off"})});
        registry.Add({"view", ViewUsage, [t](const Args& args) { return View(*t, args); }, std::nullopt,
            "RetroEng's debug views of the scene, also together",
            [](size_t) { return std::vector<std::string>{"normal", "flat", "wireframe", "unlit"}; }});
        registry.Add({"renderer", RendererUsage, [r = &registry](const Args& args) { return Render(*r, args); }, std::vector<std::string>{"render"},
            "\"style\" and \"view\" in one, as in SkyNET; alone: both now",
            [](size_t index) { return index == 0 ? std::vector<std::string>{"normal", "ascii", "engraving", ViewWord}
                : std::vector<std::string>{"normal", "flat", "wireframe", "unlit", "source", "green", "amber"}; }});
        registry.Add({"mods", "mods", [t](const Args&) { return Mods(*t); }, std::nullopt,
            "the mods and what the level took from them"});
        registry.Add({"quit", "quit", [t](const Args&) { return Quit(*t); }, std::vector<std::string>{"exit"},
            "leaves the game"});
    }

    std::string ConsoleCommands::Pos(const Placement& at)
    {
        auto x = Format(at.Feet.X);
        auto y = Format(at.Feet.Y);
        auto z = Format(at.Feet.Z);
        auto yaw = std::format("{:.0f}", MathF::RoundAwayFromZero(at.Yaw));
        auto level = std::format("--level={}", at.Level);
        return std::format("level {} arena {} at {} {} {} yaw {}\n", at.Level, at.Arena, x, y, z, yaw) +
            std::format("{} --at={},{},{},{}\n", level, x, y, z, yaw) +
            std::format("{} --teleport={},{},{},{}\n", level, at.Arena, x, y, z) +
            std::format("{} --console=\"tp {} {} {} {}\"", level, at.Arena, x, y, z);
    }

    std::string ConsoleCommands::Map(ICommandTarget& target, const Args& args)
    {
        int level = 0;
        if (args.size() < 1 || args.size() > 2 || !Str::TryParseInt(args[0], level))
        {
            return Usage("map <level> [arena]");
        }

        auto arena = args.size() > 1 ? Str::ToUpper(args[1]) : "";
        return target.Map(level, arena) ? Str::TrimEnd(std::format("Loading level {} {}", level, arena)) : std::format("No level {}", level);
    }

    std::string ConsoleCommands::Teleport(ILevelTarget& target, const Args& args)
    {
        auto words = Str::Split(Str::Join(" ", args), " ,", Str::SplitOptions::RemoveEmpty);
        std::vector<std::optional<float>> numbers;
        for (const auto& w : words)
        {
            float n = 0;
            numbers.push_back(Str::TryParseFloat(w, n) ? std::optional<float>(n) : std::nullopt);
        }

        auto arena = !words.empty() && !numbers[0] ? Str::ToUpper(words[0]) : "";
        std::vector<std::optional<float>> coordinates(numbers.begin() + (!arena.empty() ? 1 : 0), numbers.end());
        auto allNumbers = std::all_of(coordinates.begin(), coordinates.end(), [](const std::optional<float>& n) { return n.has_value(); });
        auto point = static_cast<int>(coordinates.size()) == Coordinates && allNumbers
            ? std::optional<Vector3>(Vector3(*coordinates[0], *coordinates[1], *coordinates[2]))
            : std::nullopt;
        auto valid = point || (!arena.empty() && coordinates.empty());
        if (!valid)
        {
            return Usage("tp <x y z | arena [x y z]>");
        }

        return target.Teleport(arena, point) ? Str::Split(Pos(target.Where()), '\n')[0] : std::format("No arena {}", arena);
    }

    std::string ConsoleCommands::Give(ILevelTarget& target, const Args& args)
    {
        if (args.size() != 1)
        {
            return Usage("give <all | SW_...>");
        }

        if (Str::EqualsIgnoreCase(args[0], All))
        {
            auto taken = 0;
            for (const auto* pickup : AllPickups)
            {
                if (target.Give(pickup))
                {
                    taken++;
                }
            }

            return std::format("Took {} pickups", taken);
        }

        auto pickup = Str::ToUpper(args[0]);
        if (!Kurt::Inventory::IsPickup(pickup))
        {
            return std::format("Not a pickup: {}", pickup);
        }

        return target.Give(pickup) ? std::format("Took {}", pickup) : std::format("Can't take {}", pickup);
    }

    std::string ConsoleCommands::Health(ILevelTarget& target, const Args& args)
    {
        int health = 0;
        if (args.size() != 1 || !Str::TryParseInt(args[0], health) || health < 0)
        {
            return Usage("health <n>");
        }

        target.SetHealth(health);
        return std::format("health {}", health);
    }

    std::string ConsoleCommands::Save(ILevelTarget& target, const Args& args)
    {
        if (args.size() != 1)
        {
            return Usage("save <slot>");
        }

        return target.Save(args[0]) ? std::format("Saved {}", args[0]) : "Can't save now";
    }

    std::string ConsoleCommands::Load(ICommandTarget& target, const Args& args)
    {
        if (args.size() != 1)
        {
            return Usage("load <slot>");
        }

        return target.Load(args[0]) ? std::format("Loading {}", args[0]) : std::format("No saved game {}", args[0]);
    }

    std::string ConsoleCommands::SetDifficulty(ICommandTarget& target, const Args& args)
    {
        if (args.empty())
        {
            return std::format("difficulty {}", Lower(DifficultyNames[static_cast<int>(target.Settings().Difficulty)]));
        }

        auto difficulty = Kurt::Difficulty::Easy;
        if (args.size() != 1 || !TryParseEnum(args[0], DifficultyNames, difficulty))
        {
            return Usage("difficulty [easy|normal|hard]");
        }

        target.SetDifficulty(difficulty);
        return std::format("difficulty {}", Lower(DifficultyNames[static_cast<int>(difficulty)]));
    }

    std::string ConsoleCommands::Look(ICommandTarget& target, const Args& args)
    {
        if (args.empty())
        {
            return std::format("look {}", Lower(GraphicsNames[static_cast<int>(target.Settings().Graphics)]));
        }

        auto look = Flow::Graphics::Original;
        if (args.size() != 1 || !TryParseEnum(args[0], GraphicsNames, look))
        {
            return Usage("look [original|enhanced]");
        }

        auto name = Lower(GraphicsNames[static_cast<int>(look)]);
        return target.SetLook(look) ? std::format("look {}", name) : std::format("look {}{}", name, NextLevel);
    }

    std::string ConsoleCommands::AntiAlias(ICommandTarget& target, const Args& args)
    {
        if (args.empty())
        {
            for (const auto& [name, mode] : AntiAliasings())
            {
                if (mode == target.Settings().AntiAliasing)
                {
                    return std::format("aa {}", name);
                }
            }
        }

        if (args.size() != 1)
        {
            return Usage("aa [off|2x|4x]");
        }

        auto found = AntiAliasings().find(Str::ToLower(args[0]));
        if (found == AntiAliasings().end())
        {
            return Usage("aa [off|2x|4x]");
        }

        target.SetAntiAliasing(found->second);
        return std::format("aa {}", Str::ToLower(args[0]));
    }

    std::string ConsoleCommands::Stereo(ICommandTarget& target, const Args& args)
    {
        const std::string usage = "stereo <off|sbs|sbsfull|crossview|int|intr|tab|tabr|vr> [separation] [convergence]";
        auto stereo = Engine::Render::Stereo::Off;
        if (args.size() < 1 || args.size() > 3 || !Engine::Render::StereoModes::TryParse(args[0], stereo))
        {
            return Usage(usage);
        }

        std::optional<float> separation;
        std::optional<float> convergence;
        float separationValue = 0;
        if (args.size() > 1 && Str::TryParseFloat(args[1], separationValue))
        {
            separation = separationValue;
        }
        else if (args.size() > 1)
        {
            return Usage(usage);
        }

        float convergenceValue = 0;
        if (args.size() > 2 && Str::TryParseFloat(args[2], convergenceValue))
        {
            convergence = convergenceValue;
        }
        else if (args.size() > 2)
        {
            return Usage(usage);
        }

        target.SetStereo(stereo, separation, convergence);
        return std::format("stereo {}", Str::ToLower(args[0]));
    }

    std::string ConsoleCommands::TimeScale(ICommandTarget& target, const Args& args)
    {
        if (args.empty())
        {
            return std::format("timescale {}", Str::FromFloat(target.TimeScale()));
        }

        float scale = 0;
        if (args.size() != 1 || !Str::TryParseFloat(args[0], scale) || scale <= 0.f || scale > MaxTimeScale)
        {
            return Usage(std::format("timescale [x] (above 0, to {})", Str::FromFloat(MaxTimeScale)));
        }

        target.SetTimeScale(scale);
        return std::format("timescale {}", Str::FromFloat(scale));
    }

    std::string ConsoleCommands::Mods(ICommandTarget& target)
    {
        auto list = target.ModList();
        auto lines = !list.empty() ? list : std::vector<std::string>{"No mods in mods/"};
        if (auto level = target.Level())
        {
            auto modLines = level->Mods().Lines();
            lines.insert(lines.end(), modLines.begin(), modLines.end());
        }

        return Str::Join("\n", lines);
    }

    std::string ConsoleCommands::Quit(ICommandTarget& target)
    {
        target.Quit();
        return "";
    }

    std::string ConsoleCommands::InLevel(ICommandTarget& target, const std::function<std::string(ILevelTarget&)>& run)
    {
        auto level = target.Level();
        return level ? run(*level) : NotInLevel;
    }

    std::string ConsoleCommands::Session(ICommandTarget& target, const std::string& name, Switch value)
    {
        return std::format("{} {}{}", name, Name(value), target.Level() == nullptr ? NextLevel : "");
    }

    std::string ConsoleCommands::Name(Switch value)
    {
        return Lower(SwitchNames[static_cast<int>(value)]);
    }

    std::string ConsoleCommands::Lower(const std::string& name)
    {
        return Str::ToLower(name);
    }

    std::string ConsoleCommands::Format(float value)
    {
        return std::format("{:.2f}", value);
    }
}
