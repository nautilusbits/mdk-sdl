#pragma once

#include <map>
#include <string>
#include <vector>

namespace Mdk::Game::DevTools
{
    class CommandRegistry;
    class ICommandTarget;

    // Keys and mouse buttons that run console lines in a level, kept in the settings.
    //   bind f5 "god;noclip" ──► Settings.KeyLines ["F5"] ──► F5 pressed ──► registry
    struct KeyCommands
    {
        static void Register(CommandRegistry& registry, ICommandTarget& target);

    private:
        using Args = std::vector<std::string>;
        using Lines = std::map<std::string, std::string>;

        // "bind f5 god" sets, "bind f5" shows.
        static std::string Bind(ICommandTarget& target, const CommandRegistry& registry, const Args& args);

        static std::string Unbind(ICommandTarget& target, const Args& args);

        static std::string UnbindAll(ICommandTarget& target);

        static std::string List(const Lines& lines);
    };
}
