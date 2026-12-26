#pragma once

#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "core/Numerics.h"
#include "engine/render/Renderer.h"

namespace Mdk::Game::Kurt
{
    // The 3D Kurt's shadow: his sprite has one painted in, and without it he seems to float. His body
    // along the sun, drawn into a small image each frame, in every arena, also where no sun shines.
    // It lies on whatever floor is under him, cell by cell, and ends at a ledge.
    //      ＼  o
    //       ＼/|\               ┌┬┬┬┐
    //         / \▃▅▆▅▃___      ├┼┼┼┤ each corner on the floor under it;
    //                    |      └┴┴┴┘ a cell over the edge is left out
    class KurtShadow
    {
    public:
        // The height of the floor under a point; none: there is no floor.
        using FloorAt = std::function<std::optional<float>(Vector3 point)>;

        explicit KurtShadow(Engine::Render::Renderer& renderer);

        // Queues the shadow of a body (triangles' corners in the world) from its feet, the floor this far
        // below them: in the air it stays under him, to land by.
        void Draw(std::span<const Vector3> body, Vector3 feet, float height, const FloorAt& floor);

        // Where the shadow is: a square around its middle.
        struct Patch
        {
            Vector3 Middle;
            float Radius = 0.f;
        };

        // The body's shadow at the feet's height, soft at its rim: 0 none, 255 full, ImageSide a side,
        // over the patch returned.
        static Patch Cast(std::span<const Vector3> body, Vector3 feet, Vector3 light, std::vector<byte>& cover);

        // How dark it is with the floor this far under the feet: less with height, none at FadeHeight.
        static float Darkness(float height) { return Dark * Math::Clamp(1.f - height / FadeHeight, 0.f, 1.f); }

        // The cells on the floor around a middle, two triangles each, their UVs over the image.
        static void Lay(Vector3 middle, float radius, const FloorAt& floor, std::vector<Engine::Render::Vertex>& vertices);

        // The deepest floor that still gets a spot (units under the feet).
        static constexpr float FadeHeight = 25.f;
        static constexpr int Cells = 10;
        static constexpr int ImageSide = 96;

    private:
        // Mixed as linear light: this leaves a quarter of what the eye sees. The sprite's is black.
        static constexpr float Dark = 0.95f;
        // The largest shadow: the chute's lines would make it coarse.
        static constexpr float MaxRadius = 4.f;
        // A body wider than this (half) is a broken mod's: no shadow.
        static constexpr float MaxReach = 1.0e6f;
        // Texels its rim is soft over.
        static constexpr int Soft = 1;
        // Over the floor by this much, or the two would fight for the same depth.
        static constexpr float Above = 0.04f;
        // A cell steeper than this (rise over side) hangs over a ledge.
        static constexpr float MaxRise = 2.f;

        Engine::Render::Renderer& _renderer;
        std::optional<int> _image;
        int _mesh = 0;
        std::vector<Engine::Render::Vertex> _vertices;
        // The image: white, the shadow its alpha.
        std::vector<byte> _cover;
        std::vector<byte> _rgba;

        // Texels looked at for one shadow: Kurt takes a tenth, a broken mod's body stops there.
        static constexpr int MaxTexels = 50 * ImageSide * ImageSide;

        // Fills a triangle's texels; how many it looked at.
        static int Fill(Vector2 a, Vector2 b, Vector2 c, std::vector<byte>& cover);

        // Averages each texel with its neighbours, along the rows, then the columns.
        static void Soften(std::vector<byte>& cover);
    };
}
