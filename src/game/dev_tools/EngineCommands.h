#pragma once

#include <string>
#include <vector>

namespace Mdk::Game::Flow
{
    class Settings;
}

namespace Mdk::Game::DevTools
{
    class CommandRegistry;
    class ICommandTarget;

    // The console's commands of the engine: the display, the sound, the picture's style, what the
    // program runs on. A setting's command alone prints its value.
    struct EngineCommands
    {
        static void Register(CommandRegistry& registry, ICommandTarget& target);

    private:
        using Args = std::vector<std::string>;

        static std::string VSync(ICommandTarget& target, const Args& args);

        static std::string FrameLimit(ICommandTarget& target, const Args& args);

        // "scale auto", "scale 50".
        static std::string Scale(ICommandTarget& target, const Args& args);

        static std::string Gamma(ICommandTarget& target, const Args& args);

        static std::string Quality(ICommandTarget& target, const Args& args);

        // "style ascii green": the scene's picture; the HUD and the menus stay.
        static std::string Style(ICommandTarget& target, const Args& args);

        // "volume", "volume music", "volume music 30".
        static std::string Volume(ICommandTarget& target, const Args& args);

        // "effects", "effects shadows sun", "effects relief off".
        static std::string Effects(ICommandTarget& target, const Args& args);

        static int& VolumeOf(Flow::Settings& settings, size_t bus);

        // "screenshot", "screenshot shot.bmp".
        static std::string Screenshot(ICommandTarget& target, const Args& args);
    };
}
