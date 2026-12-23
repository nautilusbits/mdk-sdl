#include "game/dev_tools/CommandText.h"

#include <cctype>

namespace Mdk::Game::DevTools
{
    std::vector<std::vector<std::string>> CommandText::Parse(const std::string& line)
    {
        std::vector<std::vector<std::string>> commands;
        std::vector<std::string> words;
        std::string word;
        auto quoted = false;
        auto endWord = [&]
        {
            if (!word.empty())
            {
                words.push_back(std::move(word));
            }

            word.clear();
        };
        auto endCommand = [&]
        {
            endWord();
            if (!words.empty())
            {
                commands.push_back(std::move(words));
            }

            words.clear();
        };

        for (auto c : line)
        {
            if (c == Quote)
            {
                quoted = !quoted;
            }
            else if (quoted)
            {
                word += c;
            }
            else if (c == CommandSeparator)
            {
                endCommand();
            }
            else if (std::isspace(static_cast<unsigned char>(c)))
            {
                endWord();
            }
            else
            {
                word += c;
            }
        }

        endCommand();
        return commands;
    }
}
