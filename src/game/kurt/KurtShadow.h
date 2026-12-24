#pragma once

#include <functional>
#include <optional>
#include <vector>

#include "core/Numerics.h"
#include "engine/render/Renderer.h"

namespace Mdk::Game::Kurt
{
    // The soft dark spot under the 3D Kurt: his sprite has one painted in, and without it he seems to
    // float. It lies on whatever floor is under him, cell by cell, and ends at a ledge.
    //        o
    //       /|\                 ┌┬┬┬┐
    //    ▁▂▃▅▆▅▃▂▁___           ├┼┼┼┤ each corner on the floor under it;
    //                |          └┴┴┴┘ a cell over the edge is left out
    class KurtShadow
    {
    public:
        // The height of the floor under a point; none: there is no floor.
        using FloorAt = std::function<std::optional<float>(Vector3 point)>;

        explicit KurtShadow(Engine::Render::Renderer& renderer);

        // Queues the spot under feet, the floor this far below them.
        void Draw(Vector3 feet, float height, const FloorAt& floor);

        // How dark it is with the floor this far under the feet: less with height, none at FadeHeight.
        static float Darkness(float height) { return Dark * Math::Clamp(1.f - height / FadeHeight, 0.f, 1.f); }

        // How far it reaches from the middle: wider with height.
        static float Radius(float height) { return NearRadius + MathF::Max(height, 0.f) * Spread; }

        // The cells on the floor around a middle, two triangles each, their UVs over the spot's image.
        static void Lay(Vector3 middle, float radius, const FloorAt& floor, std::vector<Engine::Render::Vertex>& vertices);

        // The deepest floor that still gets a spot (units under the feet).
        static constexpr float FadeHeight = 25.f;
        static constexpr int Cells = 8;

    private:
        // Mixed as linear light: this halves what the eye sees.
        static constexpr float Dark = 0.85f;
        static constexpr float NearRadius = 1.7f;
        static constexpr float Spread = 0.05f;
        // Over the floor by this much, or the two would fight for the same depth.
        static constexpr float Above = 0.04f;
        // A cell steeper than this (rise over side) hangs over a ledge.
        static constexpr float MaxRise = 2.f;
        static constexpr int ImageSide = 64;

        Engine::Render::Renderer& _renderer;
        std::optional<int> _image;
        int _mesh = 0;
        std::vector<Engine::Render::Vertex> _vertices;

        // The spot: white, its alpha full in the middle and gone at the rim.
        static std::vector<byte> Spot();
    };
}
