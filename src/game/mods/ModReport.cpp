#include "game/mods/ModReport.h"

#include <format>

#include "core/DotNet.h"

namespace Mdk::Game::Mods
{
    std::string ModReport::Summary() const
    {
        return std::format("mods {}: {} images, {} models, {} sounds", Mods, Images.size(), Models.size(), Sounds.size());
    }

    std::vector<std::string> ModReport::Lines() const
    {
        std::vector<std::string> lines{Summary()};
        if (!Images.empty())
        {
            lines.push_back("images: " + Str::Join(" ", Images));
        }

        if (!Models.empty())
        {
            lines.push_back("models: " + Str::Join(" ", Models));
        }

        if (!Sounds.empty())
        {
            lines.push_back("sounds: " + Str::Join(" ", Sounds));
        }

        return lines;
    }
}
