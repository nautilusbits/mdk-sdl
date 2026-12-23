#pragma once

#include <string>

namespace Mdk::Game::DevTools
{
    // A screenshot's file name by the time it's taken: mdk-20261223-154500.bmp.
    struct ShotName
    {
        static std::string Now();
    };
}
