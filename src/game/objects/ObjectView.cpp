#include "game/objects/ObjectView.h"

#include <algorithm>

#include "game/mods/ModModels.h"

namespace Mdk::Game::Objects
{
    using Engine::Render::Material;
    using Engine::Render::Pass;
    using Engine::Render::Vertex;

    ObjectView::ObjectView(Engine::Render::Renderer& renderer, std::shared_ptr<Level::MaterialResolver> resolver)
        : _renderer(renderer), _resolver(std::move(resolver))
    {
    }

    void ObjectView::Draw(MdkObject& obj, const Look& look, Matrix4x4 transform, const MdkObject::Parts& pose,
        const Level::DoorwayPlane* doorway)
    {
        if (obj.Model == nullptr || obj.Dead)
        {
            return;
        }

        auto* layout = LayoutOf(obj.Model, look);
        if (layout == nullptr)
        {
            return;
        }

        auto hidden = obj.HiddenParts;
        auto swap = Swaps != nullptr ? Swaps->Of(*obj.Model) : nullptr;
        if (swap != nullptr)
        {
            swap->Pose(pose, hidden);
        }

        auto frame = obj.TextureFrame >= 0 ? obj.TextureFrame : 0;
        auto count = Arrange(*layout, hidden);
        auto glows = obj.EffectFrames > 0 ? Glow::Shines : Glow::Lit;
        for (auto i = 0; i < count; i++)
        {
            const auto& batch = *layout->Batches[layout->Order[i]];
            auto corners = Visible(batch, hidden);
            const auto fill = [&](std::span<Vertex> vertices)
            {
                auto at = 0;
                for (size_t c = 0; c < batch.Parts.size(); c++)
                {
                    auto part = batch.Parts[c];
                    if (IsHidden(hidden, part))
                    {
                        continue;
                    }

                    vertices[at++] = batch.Source == Source::Mod
                        ? Vertex(swap->Vertex(part, batch.Indices[c]), batch.Uvs[c])
                        : Vertex(pose[part][batch.Indices[c]], batch.Uvs[c]);
                }
            };

            const auto material = Shine(batch.Material, glows);
            if (doorway != nullptr)
            {
                _corners.resize(corners);
                fill(_corners);
                for (auto& corner : _corners)
                {
                    corner.Position = Vector3::Transform(corner.Position, transform);
                }

                if (DrawHalves(*doorway, material, frame))
                {
                    continue;
                }
            }

            int mesh = 0;
            int first = 0;
            auto vertices = _renderer.Stream(corners, mesh, first);
            if (vertices.empty())
            {
                continue;
            }

            fill(vertices);
            _renderer.Draw(mesh, first, corners, material, frame, transform);
        }
    }

    bool ObjectView::DrawHalves(const Level::DoorwayPlane& doorway, const Material& material, int frame)
    {
        const auto isWhole = std::ranges::all_of(_corners, [&doorway](const Vertex& v) { return doorway.IsPast(v.Position); });
        if (isWhole)
        {
            return false;
        }

        const auto halves = doorway.Split(_corners, Engine::Render::Primitive::Triangles);
        const auto draw = [&](const std::vector<Vertex>& half, Engine::Render::DepthBand band)
        {
            _renderer.Band = band;
            int mesh = 0;
            int first = 0;
            const auto count = static_cast<int>(half.size());
            const auto vertices = count > 0 ? _renderer.Stream(count, mesh, first) : std::span<Vertex>();
            if (vertices.empty())
            {
                return;
            }

            std::ranges::copy(half, vertices.begin());
            _renderer.Draw(mesh, first, count, material, frame);
        };
        draw(halves.Before, Engine::Render::DepthBand::Front);
        draw(halves.Past, Engine::Render::DepthBand::Back);
        return true;
    }

    bool ObjectView::DrawPart(const Formats::Model& model, int part, const Look& look, Matrix4x4 transform)
    {
        auto swap = Swaps != nullptr ? Swaps->Of(model) : nullptr;
        if (swap == nullptr || !swap->Parts[part].has_value())
        {
            return false;
        }

        const auto& mesh = *swap->Parts[part];
        const auto& surfaces = SurfacesOf(*swap, look);

        // Triangles come grouped by material: a draw per run of the same one.
        for (size_t start = 0, end = 0; start < mesh.Materials.size(); start = end)
        {
            while (end < mesh.Materials.size() && mesh.Materials[end] == mesh.Materials[start])
            {
                end++;
            }

            const auto& surface = SurfaceOf(surfaces, mesh.Materials[start]);
            if (!surface.has_value())
            {
                continue;
            }

            auto corners = static_cast<int>(end - start) * TriangleVertices;
            int stream = 0;
            int first = 0;
            auto vertices = _renderer.Stream(corners, stream, first);
            if (vertices.empty())
            {
                continue;
            }

            for (auto c = 0; c < corners; c++)
            {
                auto index = mesh.Triangles[start * TriangleVertices + c];
                vertices[c] = Vertex(mesh.Vertices[index], mesh.Uvs[index]);
            }

            _renderer.Draw(stream, first, corners, *surface, 0, transform);
        }

        return true;
    }

    ObjectView::Cost ObjectView::CostOf(const MdkObject& obj, const Look& look)
    {
        const auto* layout = obj.Model != nullptr ? LayoutOf(obj.Model, look) : nullptr;
        if (layout == nullptr)
        {
            return {};
        }

        Cost cost;
        for (const auto& batch : layout->Batches)
        {
            auto corners = Visible(*batch, obj.HiddenParts);
            cost.DrawCalls += corners > 0 ? 1 : 0;
            cost.Triangles += corners / TriangleVertices;
        }

        return cost;
    }

    int ObjectView::Arrange(Layout& layout, int hidden)
    {
        auto count = 0;
        for (size_t b = 0; b < layout.Batches.size(); b++)
        {
            auto first = Unseen;
            const auto& starts = layout.Batches[b]->FirstTriangle;
            for (size_t p = 0; p < starts.size(); p++)
            {
                if (!IsHidden(hidden, static_cast<int>(p)))
                {
                    first = std::min(first, starts[p]);
                }
            }

            if (first == Unseen)
            {
                continue;
            }

            // Insertion sort: a model has a few surfaces.
            auto at = count++;
            while (at > 0 && layout.Keys[at - 1] > first)
            {
                layout.Keys[at] = layout.Keys[at - 1];
                layout.Order[at] = layout.Order[at - 1];
                at--;
            }

            layout.Keys[at] = first;
            layout.Order[at] = static_cast<int>(b);
        }

        return count;
    }

    int ObjectView::Visible(const Batch& batch, int hidden)
    {
        auto corners = 0;
        for (size_t p = 0; p < batch.PartCorners.size(); p++)
        {
            if (!IsHidden(hidden, static_cast<int>(p)))
            {
                corners += batch.PartCorners[p];
            }
        }

        return corners;
    }

    ObjectView::Layout* ObjectView::LayoutOf(const std::shared_ptr<Formats::Model>& model, const Look& look)
    {
        auto key = std::make_pair(model.get(), look.Palette.get());
        auto found = _layouts.find(key);
        if (found == _layouts.end())
        {
            found = _layouts.emplace(key, Build(*model, look)).first;
        }

        return found->second.get();
    }

    std::shared_ptr<ObjectView::Layout> ObjectView::Build(const Formats::Model& model, const Look& look)
    {
        auto parts = static_cast<int>(model.PartList.size());
        BySurface bySurface;
        std::vector<std::shared_ptr<Batch>> batches;
        auto swap = Swaps != nullptr ? Swaps->Of(model) : nullptr;
        auto sequence = 0;
        for (auto p = 0; p < parts; p++)
        {
            const auto& part = *model.PartList[p];
            if (swap != nullptr && swap->Parts[p].has_value())
            {
                AddSwapped(p, *swap->Parts[p], SurfacesOf(*swap, look), sequence, bySurface, batches, parts);
                sequence += static_cast<int>(part.TriangleMaterials.size());
                continue;
            }

            for (size_t t = 0; t < part.TriangleMaterials.size(); t++, sequence++)
            {
                auto surface = _resolver->Resolve(part.TriangleMaterials[t], model.Materials, look.Palette, look.Archives, Pass::DoubleSided);
                if (!surface.has_value())
                {
                    continue;
                }

                const auto& s = *surface;
                auto key = std::make_pair(s.Material, Source::Model);
                auto& batch = bySurface[key];
                if (batch == nullptr)
                {
                    batch = std::make_shared<Batch>(s.Material, parts, Source::Model);
                    batches.push_back(batch);
                }

                // UVs are in texels of one frame.
                auto scale = s.Texture == nullptr ? Vector2::Zero() : Vector2(1.f / s.Texture->Width, 1.f / s.Texture->Height);
                batch->FirstTriangle[p] = std::min(batch->FirstTriangle[p], sequence);
                batch->PartCorners[p] += TriangleVertices;
                for (auto k = 0; k < TriangleVertices; k++)
                {
                    batch->Parts.push_back(p);
                    batch->Indices.push_back(part.TriangleIndices[t * TriangleVertices + k]);
                    batch->Uvs.push_back(part.TriangleUvs[t * TriangleVertices + k] * scale);
                }
            }
        }

        if (batches.empty())
        {
            return nullptr;
        }

        return std::make_shared<Layout>(std::move(batches));
    }

    void ObjectView::AddSwapped(int p, const Mods::ModelSwap::Mesh& mesh, const std::vector<std::optional<Material>>& surfaces,
        int sequence, BySurface& bySurface, std::vector<std::shared_ptr<Batch>>& batches, int parts)
    {
        for (size_t t = 0; t < mesh.Materials.size(); t++)
        {
            const auto& surface = SurfaceOf(surfaces, mesh.Materials[t]);
            if (!surface.has_value())
            {
                continue;
            }

            const auto& material = *surface;
            auto key = std::make_pair(material, Source::Mod);
            auto& batch = bySurface[key];
            if (batch == nullptr)
            {
                batch = std::make_shared<Batch>(material, parts, Source::Mod);
                batches.push_back(batch);
            }

            batch->FirstTriangle[p] = std::min(batch->FirstTriangle[p], sequence);
            batch->PartCorners[p] += TriangleVertices;
            for (auto k = 0; k < TriangleVertices; k++)
            {
                auto vertex = mesh.Triangles[t * TriangleVertices + k];
                batch->Parts.push_back(p);
                batch->Indices.push_back(vertex);
                batch->Uvs.push_back(mesh.Uvs[vertex]);
            }
        }
    }

    const std::vector<std::optional<Material>>& ObjectView::SurfacesOf(Mods::ModelSwap& swap, const Look& look)
    {
        auto key = std::make_pair(&swap, look.Palette.get());
        auto made = _surfaces.find(key);
        if (made != _surfaces.end())
        {
            return made->second;
        }

        std::vector<std::optional<Material>> materials;
        for (auto& s : swap.Surfaces)
        {
            if (s.Image.has_value())
            {
                materials.emplace_back(ImageOf(*s.Image));
                continue;
            }

            auto named = _resolver->Named(s.Name, look.Palette, look.Archives, Pass::DoubleSided);
            materials.emplace_back(named.has_value() ? named->Material : _resolver->Flat(s.Colour, Pass::DoubleSided).Material);
        }

        materials.emplace_back(_resolver->Flat(Vector4::One(), Pass::DoubleSided).Material);
        return _surfaces[key] = std::move(materials);
    }

    Material ObjectView::ImageOf(HdTextures::HdImage& image)
    {
        const auto made = _images.find(&image);
        if (made != _images.end())
        {
            return made->second;
        }

        const auto same = image.Name.empty() ? _named.end() : _named.find(image.Name);
        const auto material = same != _named.end() ? same->second : _resolver->Image(image, Pass::DoubleSided).Material;
        if (!image.Name.empty())
        {
            _named.emplace(image.Name, material);
        }

        image.Release();
        _images.emplace(&image, material);
        return material;
    }
}
