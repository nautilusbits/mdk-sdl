#include "game/kurt/KurtShadow.h"

#include <algorithm>
#include <array>
#include <limits>

#include "game/level/EnhancedLook.h"

namespace Mdk::Game::Kurt
{
    using Engine::Render::Material;
    using Engine::Render::Vertex;

    constexpr int QuadCorners = 6;

    constexpr int Channels = 4;
    constexpr byte Full = std::numeric_limits<byte>::max();

    KurtShadow::KurtShadow(Engine::Render::Renderer& renderer)
        : _renderer(renderer), _mesh(renderer.CreateDynamicMesh(Cells * Cells * QuadCorners)),
          _rgba(ImageSide * ImageSide * Channels, Full)
    {
        _image = renderer.CreateImage(ImageSide, ImageSide, _rgba);
    }

    KurtShadow::Patch KurtShadow::Cast(std::span<const Vector3> body, Vector3 feet, Vector3 light, std::vector<byte>& cover)
    {
        // Down the light to the feet's height.
        const auto slope = Vector2(light.X, light.Y) / light.Z;
        const auto flat = [&](Vector3 p) { return Vector2(p.X, p.Y) - slope * (p.Z - feet.Z); };
        cover.assign(ImageSide * ImageSide, 0);
        if (body.empty())
        {
            return Patch{feet, 0.f};
        }

        auto low = flat(body.front());
        auto high = low;
        for (const auto& p : body)
        {
            const auto at = flat(p);
            low = Vector2(std::min(low.X, at.X), std::min(low.Y, at.Y));
            high = Vector2(std::max(high.X, at.X), std::max(high.Y, at.Y));
        }

        // A free rim for the softening.
        constexpr float Rim = static_cast<float>(ImageSide) / (ImageSide - 4 * (Soft + 1));
        const auto middle = (low + high) * 0.5f;
        const auto reach = MathF::Max(high.X - low.X, high.Y - low.Y) * 0.5f * Rim;
        if (!(reach > 0.f && reach < MaxReach))
        {
            return Patch{feet, 0.f};
        }

        const auto radius = MathF::Min(reach, MaxRadius);
        const auto scale = ImageSide * 0.5f / radius;
        const auto corner = Vector2(ImageSide, ImageSide) * 0.5f - middle * scale;
        const auto texel = [&](Vector3 p) { return flat(p) * scale + corner; };
        auto left = MaxTexels;
        for (size_t i = 0; i + 2 < body.size() && left > 0; i += 3)
        {
            left -= Fill(texel(body[i]), texel(body[i + 1]), texel(body[i + 2]), cover);
        }

        Soften(cover);
        return Patch{Vector3(middle.X, middle.Y, feet.Z), radius};
    }

    int KurtShadow::Fill(Vector2 a, Vector2 b, Vector2 c, std::vector<byte>& cover)
    {
        // The texels with their middles in the triangle's box: most of a body's are too small for any.
        static constexpr float Middle = 0.5f;
        const auto texelOf = [](float at) { return static_cast<int>(std::min(std::max(0.f, at + Middle), static_cast<float>(ImageSide))); };
        const auto left = texelOf(std::min(std::min(a.X, b.X), c.X));
        const auto right = texelOf(std::max(std::max(a.X, b.X), c.X));
        const auto top = texelOf(std::min(std::min(a.Y, b.Y), c.Y));
        const auto bottom = texelOf(std::max(std::max(a.Y, b.Y), c.Y));
        if (left >= right || top >= bottom)
        {
            return 1;
        }

        const auto edge = [](Vector2 from, Vector2 to, Vector2 p) { return (to.X - from.X) * (p.Y - from.Y) - (to.Y - from.Y) * (p.X - from.X); };
        const auto area = edge(a, b, c);
        if (area == 0.f)
        {
            return 1;
        }

        for (auto y = top; y < bottom; y++)
        {
            for (auto x = left; x < right; x++)
            {
                auto& texel = cover[y * ImageSide + x];
                if (texel == Full)
                {
                    continue;
                }

                // Either side out: a body's back faces cast as its front ones.
                const Vector2 p(x + Middle, y + Middle);
                if (edge(a, b, p) * area >= 0.f && edge(b, c, p) * area >= 0.f && edge(c, a, p) * area >= 0.f)
                {
                    texel = Full;
                }
            }
        }

        return (bottom - top) * (right - left);
    }

    void KurtShadow::Soften(std::vector<byte>& cover)
    {
        constexpr int Width = 2 * Soft + 1;
        const auto along = [&](int step, int line)
        {
            for (auto l = 0; l < ImageSide; l++)
            {
                std::array<int, ImageSide> was;
                for (auto i = 0; i < ImageSide; i++)
                {
                    was[i] = cover[l * line + i * step];
                }

                for (auto i = 0; i < ImageSide; i++)
                {
                    auto sum = 0;
                    for (auto k = std::max(i - Soft, 0); k <= std::min(i + Soft, ImageSide - 1); k++)
                    {
                        sum += was[k];
                    }

                    cover[l * line + i * step] = static_cast<byte>(sum / Width);
                }
            }
        };

        along(1, ImageSide);
        along(ImageSide, 1);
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

    void KurtShadow::Draw(std::span<const Vector3> body, Vector3 feet, float height, const FloorAt& floor)
    {
        const auto dark = Darkness(height);
        if (!_image || dark <= 0.f)
        {
            return;
        }

        const auto patch = Cast(body, feet, Level::EnhancedLook::SunDirection(), _cover);
        if (patch.Radius <= 0.f)
        {
            return;
        }

        Lay(patch.Middle, patch.Radius, floor, _vertices);
        if (_vertices.empty())
        {
            return;
        }

        for (size_t i = 0; i < _cover.size(); i++)
        {
            _rgba[i * Channels + Channels - 1] = _cover[i];
        }

        _renderer.UpdateTexture(*_image, ImageSide, ImageSide, _rgba);

        const Material material(*_image, Material::None, Vector4(0.f, 0.f, 0.f, dark), 1, Engine::Render::Pass::Blended, 0.f,
            Engine::Render::Shading::Image, Engine::Render::Blend::Alpha, 1);
        _renderer.UpdateMesh(_mesh, _vertices);
        _renderer.Draw(_mesh, 0, static_cast<int>(_vertices.size()), material);
    }
}
