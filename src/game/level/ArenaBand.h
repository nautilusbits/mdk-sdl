#pragma once

#include <optional>
#include <span>
#include <string>

#include "core/Numerics.h"
#include "engine/render/DepthBands.h"
#include "formats/Dti.h"
#include "game/level/DoorwayPlane.h"

namespace Mdk::Game::Level
{
    // The bands of a frame's two drawn arenas. The original draws the camera's arena over the other
    // one, without a depth buffer (0x41df35): LEVEL4's MEAT_3 reaches back over the tunnel to it,
    // yet the tunnel shows. Only what lies before the doorway between them is over everything:
    // past it both are told apart by depth, or CMEAT_5's walls would show MEAT_5's plain behind.
    //
    //     camera's arena │ other arena
    //       eye ●────────┼────────────►
    //   front: camera's  │  back: both, by depth
    //   back: the other's│
    //                 doorway
    class ArenaBand
    {
    public:
        // The bands for the drawn arenas, seen by an eye in the camera's.
        ArenaBand(const Formats::Dti& dti, std::span<const std::string> drawn, std::string camera, Vector3 eye);

        const std::string& Camera() const { return _camera; }

        // The other drawn arena, "" without one.
        const std::string& Other() const { return _other; }

        // The doorway to the other arena, while the eye is before it.
        const std::optional<DoorwayPlane>& Doorway() const { return _doorway; }

        // The doorway something at a place in an arena is split at when it reaches back over it, or null: past
        // it, yet of the camera's arena. Its part before the doorway belongs in front, as the walls'.
        const DoorwayPlane* Splits(const std::string& arena, Vector3 position) const;

        // The band of something at a place in an arena. Kurt's sprite and board are in front.
        Engine::Render::DepthBand Of(const std::string& arena, Vector3 position) const;

    private:
        std::string _camera;
        std::string _other;
        std::optional<DoorwayPlane> _doorway;
    };
}
