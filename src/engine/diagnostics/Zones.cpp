#include "engine/diagnostics/Zones.h"

namespace Mdk::Engine::Diagnostics
{
    void Zones::Set(ZoneTiming timing)
    {
        const auto wanted = timing == ZoneTiming::On ? retroeng::devtools::ZoneTiming::On : retroeng::devtools::ZoneTiming::Off;
        if (_zones.timing() != wanted)
        {
            _zones.set(wanted);
        }
    }

    std::vector<ZoneTime> Zones::Times() const
    {
        std::vector<retroeng::ZoneTime> measured;
        _zones.copy(measured);
        std::vector<ZoneTime> times;
        times.reserve(measured.size());
        for (const auto& zone : measured)
        {
            times.push_back({zone.name, zone.milliseconds, zone.calls, zone.other_thread});
        }

        return times;
    }
}
