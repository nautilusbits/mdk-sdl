#include "game/dev_tools/KeyCommands.h"

#include <format>

#include "core/DotNet.h"
#include "engine/platform/Input.h"
#include "game/dev_tools/CommandRegistry.h"
#include "game/dev_tools/CommandText.h"
#include "game/dev_tools/ICommandTarget.h"
#include "game/flow/Settings.h"

namespace Mdk::Game::DevTools
{
    using Engine::Platform::Input;

    namespace
    {
        constexpr const char* BindUsage = "bind <key> [\"command; command\"]";
        constexpr const char* UnbindUsage = "unbind <key>";

        std::string Line(const std::string& control, const std::string& line) { return std::format("{}: {}", control, line); }
    }

    void KeyCommands::Register(CommandRegistry& registry, ICommandTarget& target)
    {
        auto* t = &target;
        auto* r = &registry;
        registry.Add({"bind", BindUsage, [t, r](const Args& args) { return Bind(*t, *r, args); }, std::nullopt,
            "a key or mouse button runs commands in a level (saved): bind f5 \"god; noclip\"", {}});
        registry.Add({"unbind", UnbindUsage, [t](const Args& args) { return Unbind(*t, args); }, std::nullopt,
            "the key runs no commands",
            [t](size_t)
            {
                std::vector<std::string> keys;
                for (const auto& [key, line] : t->Settings().KeyLines)
                {
                    keys.push_back(key);
                }

                return keys;
            }});
        registry.Add({"unbindall", "unbindall", [t](const Args&) { return UnbindAll(*t); }, std::nullopt, "no key runs commands", {}});
        registry.Add({"bindlist", "bindlist", [t](const Args&) { return List(t->Settings().KeyLines); }, std::nullopt,
            "the keys that run commands", {}});
    }

    std::string KeyCommands::Bind(ICommandTarget& target, const CommandRegistry& registry, const Args& args)
    {
        if (args.empty())
        {
            return std::format("Usage: {}", BindUsage);
        }

        auto control = Input::ControlName(args[0]);
        if (!control)
        {
            return std::format("No key {}", args[0]);
        }

        if (Flow::Settings::IsTakenKey(*control))
        {
            return std::format("{} is taken", *control);
        }

        auto& lines = target.Settings().KeyLines;
        if (args.size() == 1)
        {
            auto found = lines.find(*control);
            return found != lines.end() ? Line(*control, found->second) : std::format("{} runs nothing", *control);
        }

        auto line = Str::Trim(Str::Join(" ", Args(args.begin() + 1, args.end())));
        if (line.empty())
        {
            return std::format("Usage: {}", BindUsage);
        }

        // "bind left mouse pos" without quotes would bind Left to "mouse pos".
        for (const auto& words : CommandText::Parse(line))
        {
            if (registry.Find(words[0]) == nullptr)
            {
                return std::format("Unknown command: {}", words[0]);
            }
        }

        lines[*control] = line;
        target.ApplySettings();
        auto action = target.ActionOf(*control);
        return Line(*control, line) + (action.empty() ? "" : std::format(" (and the game's {})", action));
    }

    std::string KeyCommands::Unbind(ICommandTarget& target, const Args& args)
    {
        // "unbind left mouse" works without quotes too.
        auto name = Str::Join(" ", args);
        if (name.empty())
        {
            return std::format("Usage: {}", UnbindUsage);
        }

        auto control = Input::ControlName(name);
        if (!control)
        {
            return std::format("No key {}", name);
        }

        if (target.Settings().KeyLines.erase(*control) == 0)
        {
            return std::format("{} runs nothing", *control);
        }

        target.ApplySettings();
        return std::format("{} unbound", *control);
    }

    std::string KeyCommands::UnbindAll(ICommandTarget& target)
    {
        auto& lines = target.Settings().KeyLines;
        auto count = lines.size();
        lines.clear();
        target.ApplySettings();
        return std::format("{} keys unbound", count);
    }

    std::string KeyCommands::List(const Lines& lines)
    {
        std::vector<std::string> list;
        for (const auto& [control, line] : lines)
        {
            list.push_back(Line(control, line));
        }

        return !list.empty() ? Str::Join("\n", list) : "No key runs commands";
    }
}
