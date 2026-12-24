#include "game/kurt/KurtShadow.h"

#include <algorithm>
#include <array>
#include <limits>

namespace Mdk::Game::Kurt
{
    using Engine::Render::Material;
    using Engine::Render::Vertex;

    constexpr int QuadCorners = 6;

    KurtShadow::KurtShadow(Engine::Render::Renderer& renderer)
        : _renderer(renderer), _image(renderer.CreateImage(ImageSide, ImageSide, Spot())),
          _mesh(renderer.CreateDynamicMesh(Cells * Cells * QuadCorners))
    {
    }

    std::vector<byte> KurtShadow::Spot()
    {
        constexpr int Channels = 4;
        constexpr float Full = std::numeric_limits<byte>::max();
        std::vector<byte> rgba(ImageSide * ImageSide * Channels, std::numeric_limits<byte>::max());
        for (auto y = 0; y < ImageSide; y++)
        {
            for (auto x = 0; x < ImageSide; x++)
            {
                const auto at = (Vector2(x + 0.5f, y + 0.5f) / static_cast<float>(ImageSide) - Vector2(0.5f, 0.5f)) * 2.f;
                const auto in = MathF::Max(1.f - at.Length(), 0.f);

                // Smooth at the rim and in the middle.
                rgba[(y * ImageSide + x) * Channels + 3] = static_cast<byte>(in * in * (3.f - 2.f * in) * Full);
            }
        }

        return rgba;
    }

    void KurtShadow::Lay(Vector3 middle, float radius, const FloorAt& floor, std::vector<Vertex>& vertices)
    {
        vertices.clear();
        const auto side = radius * 2.f / Cells;

        // The corners' heights first: the cells share them.
        std::array<std::optional<float>, (Cells + 1) * (Cells + 1)> heights;
        const auto corner = [&](int x, int y) { return middle + Vector3(x * side - radius, y * side - radius, 0.f); };
        for (auto y = 0; y <= Cells; y++)
        {
            for (auto x = 0; x <= Cells; x++)
            {
                heights[y * (Cells + 1) + x] = floor(corner(x, y));
            }
        }

        const auto height = [&](int x, int y) { return heights[y * (Cells + 1) + x]; };
        const auto vertex = [&](int x, int y)
        {
            auto at = corner(x, y);
            at.Z = *height(x, y) + Above;
            return Vertex(at, Vector2(x, y) / static_cast<float>(Cells));
        };

        for (auto y = 0; y < Cells; y++)
        {
            for (auto x = 0; x < Cells; x++)
            {
                const std::array around{height(x, y), height(x + 1, y), height(x, y + 1), height(x + 1, y + 1)};
                if (std::ranges::any_of(around, [](const auto& h) { return !h.has_value(); }))
                {
                    continue;
                }

                const auto [low, high] = std::ranges::minmax(around, {}, [](const auto& h) { return *h; });
                if (*high - *low > side * MaxRise)
                {
                    continue;
                }

                const std::array quad{vertex(x, y), vertex(x + 1, y), vertex(x + 1, y + 1), vertex(x, y), vertex(x + 1, y + 1), vertex(x, y + 1)};
                vertices.insert(vertices.end(), quad.begin(), quad.end());
            }
        }
    }

    void KurtShadow::Draw(Vector3 feet, float height, const FloorAt& floor)
    {
        const auto dark = Darkness(height);
        if (!_image || dark <= 0.f)
        {
            return;
        }

        Lay(feet, Radius(height), floor, _vertices);
        if (_vertices.empty())
        {
            return;
        }

        const Material material(*_image, Material::None, Vector4(0.f, 0.f, 0.f, dark), 1, Engine::Render::Pass::Blended, 0.f,
            Engine::Render::Shading::Image, Engine::Render::Blend::Alpha, 1);
        _renderer.UpdateMesh(_mesh, _vertices);
        _renderer.Draw(_mesh, 0, static_cast<int>(_vertices.size()), material);
    }
}
