#include "game/dev_tools/CommandRegistry.h"

#include <algorithm>
#include <cctype>

#include "core/DotNet.h"
#include "game/dev_tools/CommandText.h"

namespace Mdk::Game::DevTools
{
    std::vector<std::string> Command::Names() const
    {
        std::vector<std::string> names{Name};
        if (Aliases)
        {
            names.insert(names.end(), Aliases->begin(), Aliases->end());
        }

        return names;
    }

    void CommandRegistry::Add(const Command& command)
    {
        auto shared = std::make_shared<Command>(command);
        _commands.push_back(shared);
        for (const auto& name : shared->Names())
        {
            _byName[name] = shared;
        }
    }

    std::vector<std::string> CommandRegistry::Run(const std::string& line)
    {
        std::vector<std::string> output;
        for (const auto& words : CommandText::Parse(line))
        {
            auto found = _byName.find(words[0]);
            auto text = found != _byName.end()
                ? found->second->Run(std::vector<std::string>(words.begin() + 1, words.end()))
                : std::format("Unknown command: {}", words[0]);
            auto lines = Str::Split(text, '\n', Str::SplitOptions::RemoveEmpty);
            output.insert(output.end(), lines.begin(), lines.end());
        }

        return output;
    }

    std::shared_ptr<Command> CommandRegistry::Find(const std::string& name) const
    {
        auto found = _byName.find(name);
        return found != _byName.end() ? found->second : nullptr;
    }

    std::vector<std::string> CommandRegistry::Candidates(const std::vector<std::string>& before) const
    {
        std::vector<std::string> names;
        if (!before.empty())
        {
            auto command = Find(before[0]);
            return command != nullptr && command->Arguments ? command->Arguments(before.size() - 1) : names;
        }

        for (const auto& [name, command] : _byName)
        {
            names.push_back(name);
        }

        return names;
    }

    std::tuple<std::string, std::vector<std::string>> CommandRegistry::Complete(const std::string& line)
    {
        // The last word starts after the last separator; the words before it are its command's.
        auto separator = line.find_last_of(" ;");
        auto start = separator == std::string::npos ? 0 : separator + 1;
        auto word = line.substr(start);
        auto from = line.rfind(';');
        auto before = line.substr(from == std::string::npos ? 0 : from + 1, start - (from == std::string::npos ? 0 : from + 1));
        auto commands = CommandText::Parse(before);
        auto words = commands.empty() ? std::vector<std::string>{} : commands[0];
        if (words.empty() && word.empty())
        {
            return {line, {}};
        }

        std::vector<std::string> matches;
        for (const auto& candidate : Candidates(words))
        {
            if (Str::StartsWithIgnoreCase(candidate, word))
            {
                matches.push_back(candidate);
            }
        }

        std::sort(matches.begin(), matches.end());
        switch (matches.size())
        {
            case 0:
                return {line, matches};
            case 1:
                return {line.substr(0, start) + matches[0] + " ", matches};
            default:
                return {line.substr(0, start) + CommonStart(matches), matches};
        }
    }

    std::string CommandRegistry::CommonStart(const std::vector<std::string>& names)
    {
        size_t length = names[0].size();
        for (const auto& n : names)
        {
            length = std::min(length, n.size());
        }

        size_t common = 0;
        auto lower = [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); };
        auto allMatch = [&]
        {
            return std::all_of(names.begin(), names.end(), [&](const std::string& n) { return lower(n[common]) == lower(names[0][common]); });
        };
        while (common < length && allMatch())
        {
            common++;
        }

        return names[0].substr(0, common);
    }
}
