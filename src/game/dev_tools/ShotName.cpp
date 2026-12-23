#include "game/dev_tools/ShotName.h"

#include <ctime>
#include <format>

namespace Mdk::Game::DevTools
{
    std::string ShotName::Now()
    {
        auto now = std::time(nullptr);
        char stamp[32];
        std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", std::localtime(&now));
        return std::format("mdk-{}.bmp", stamp);
    }
}
