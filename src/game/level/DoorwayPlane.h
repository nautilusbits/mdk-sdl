#pragma once

#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/Numerics.h"
#include "engine/render/Renderer.h"
#include "formats/Dti.h"

namespace Mdk::Game::Level
{
    // The doorway between two arenas as a plane across an axis.
    //    before it │ past it
    //      eye ●───┼───► Way
    //           doorway
    struct DoorwayPlane
    {
        // A mesh's triangles or lines on each side; those in the plane, the wall around the
        // doorway, count as before it.
        struct Halves
        {
            std::vector<Engine::Render::Vertex> Before;
            std::vector<Engine::Render::Vertex> Past;
        };

        // The axis across the doorway, the way out of the first arena along it, the place.
        int Axis = 0;
        float Way = 1.0f;
        float At = 0.0f;

        // The doorway from an arena to another, or nothing without one across an axis (the 1996
        // demo's have no direction: both ends' must be opposite).
        static std::optional<DoorwayPlane> Between(const Formats::Dti& dti, const std::string& from, const std::string& to);

        // The arena under a point through an open bottom of its arena, or "" (LEVEL6: COLYM_4's to OLYM_5).
        static std::string ArenaBelow(const Formats::Dti& dti, const std::string& arena, Vector3 point);

        // How far past the doorway a point is; negative before it.
        float Past(Vector3 point) const;

        // Whether a point is past it. A door standing in the plane isn't.
        bool IsPast(Vector3 point) const { return Past(point) > Tolerance; }

        Halves Split(std::span<const Engine::Render::Vertex> vertices, Engine::Render::Primitive primitive) const;

    private:
        // The plane's own surfaces are within rounding of it.
        static constexpr float Tolerance = 0.05f;

        // The point where an edge crosses the plane.
        Engine::Render::Vertex Crossing(const Engine::Render::Vertex& a, const Engine::Render::Vertex& b) const;

        // Appends what of a line or triangle lies on a side (1 past, -1 before).
        void Clip(std::span<const Engine::Render::Vertex> shape, float side, std::vector<Engine::Render::Vertex>& kept) const;
    };
}
