#pragma once

#include <string>
#include <vector>

#include <retroeng/core/overlay_zones.h>
#include <retroeng/core/prof.h>

namespace Mdk::Engine::Diagnostics
{
    // A named part of a frame, timed by RetroEng's profiler with its own ones; costs next to
    // nothing while nobody measures.
    //   { Zone zone("Objects"); ... }
    class Zone
    {
    public:
        explicit Zone(const char* name) : _scope(retroeng::Prof::zone(name)) {}

    private:
        retroeng::ZoneScope _scope;
    };

    // A zone's milliseconds a frame (over about the last 10) and its runs in the last one.
    struct ZoneTime
    {
        std::string Name;
        float Milliseconds = 0;
        int Calls = 0;
        // Ran on another thread than the game's.
        bool IsElsewhere = false;
    };

    enum class ZoneTiming { Off, On };

    // Times the zones, the game's and the engine's, while the debug overlay is shown. For the
    // game's thread.
    class Zones
    {
    public:
        void Set(ZoneTiming timing);

        std::vector<ZoneTime> Times() const;

        // The frame is over: its times go into the averages.
        static void EndFrame() { retroeng::Prof::frame(); }

    private:
        retroeng::devtools::OverlayZones _zones;
    };
}
