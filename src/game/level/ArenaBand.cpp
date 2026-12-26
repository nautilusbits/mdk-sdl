#include "game/level/ArenaBand.h"

#include <utility>

namespace Mdk::Game::Level
{
    using Engine::Render::DepthBand;

    ArenaBand::ArenaBand(const Formats::Dti& dti, std::span<const std::string> drawn, std::string camera, Vector3 eye)
        : _camera(std::move(camera))
    {
        for (const auto& arena : drawn)
        {
            if (arena != _camera)
            {
                _other = arena;
            }
        }

        const auto doorway = DoorwayPlane::Between(dti, _camera, _other);
        if (doorway.has_value() && doorway->Past(eye) < 0.0f)
        {
            _doorway = doorway;
        }
    }

    const DoorwayPlane* ArenaBand::Splits(const std::string& arena, Vector3 position) const
    {
        return arena == _camera && Of(arena, position) == DepthBand::Back ? &*_doorway : nullptr;
    }

    DepthBand ArenaBand::Of(const std::string& arena, Vector3 position) const
    {
        const auto isPast = _doorway.has_value() && _doorway->IsPast(position);
        return arena == _camera && !isPast ? DepthBand::Front : DepthBand::Back;
    }
}
