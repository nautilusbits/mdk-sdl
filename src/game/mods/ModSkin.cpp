#include "game/mods/ModSkin.h"

#include <algorithm>
#include <map>

#include "game/mods/ModCatalog.h"

namespace Mdk::Game::Mods
{
    using Formats::Glb;

    std::shared_ptr<ModSkin> ModSkin::Of(const Glb::Scene& scene, const Formats::Model& model, std::vector<std::string>& unknown)
    {
        std::map<std::string, int, FolderLess> parts;
        for (int p = 0; p < std::ssize(model.PartList); p++)
        {
            parts.emplace(ModelSwap::PartName(model, p), p);
        }

        auto partOf = [&](const std::string& name)
        {
            const auto found = parts.find(name);
            if (found != parts.end())
            {
                return found->second;
            }

            unknown.push_back(name);
            return NoPart;
        };

        auto skin = std::make_shared<ModSkin>();
        for (const auto& mesh : scene.Meshes)
        {
            // An unskinned mesh is its part's alone, already in the rest pose.
            const auto first = static_cast<int>(skin->_joints.size());
            if (mesh.Joints.empty())
            {
                skin->_joints.push_back(Joint{partOf(mesh.Name), Matrix4x4::Identity()});
            }

            for (const auto& j : mesh.Joints)
            {
                skin->_joints.push_back(Joint{partOf(j.Name), ToMdk(j.ToPose)});
            }

            const auto known = std::find_if(skin->_joints.begin() + first, skin->_joints.end(), [](const Joint& j) { return j.Part != NoPart; });
            if (known == skin->_joints.end())
            {
                continue;
            }

            for (const auto& primitive : mesh.Primitives)
            {
                skin->Add(primitive, first, static_cast<int>(known - skin->_joints.begin()));
            }
        }

        if (skin->_vertices.empty())
        {
            return nullptr;
        }

        for (const auto& p : model.PartList)
        {
            skin->_fits.emplace_back(p->Vertices, p->TriangleIndices);
        }

        // A primitive without a material takes the white one at the end.
        skin->Surfaces = ModelSwap::SurfacesOf(scene);
        skin->Surfaces.push_back(ModelSwap::Surface{"", Vector4::One(), std::nullopt});
        skin->Join(static_cast<int>(skin->Surfaces.size()) - 1);
        skin->_partMoves.resize(skin->_fits.size());
        skin->_moves.resize(skin->_joints.size());
        skin->_posed.resize(skin->_vertices.size());
        return skin;
    }

    void ModSkin::Join(int plain)
    {
        std::map<int, std::vector<int>> bySurface;
        size_t corners = 0;
        for (const auto& b : Batches)
        {
            if (b.Corners.empty())
            {
                continue;
            }

            auto& joined = bySurface[b.Surface >= 0 && b.Surface < plain ? b.Surface : plain];
            joined.insert(joined.end(), b.Corners.begin(), b.Corners.end());
            corners += b.Corners.size();
        }

        if (corners > MaxCorners || _vertices.size() > MaxCorners || bySurface.size() > MaxBatches)
        {
            throw InvalidDataException("Skin of over 200,000 triangles or 256 materials");
        }

        Batches.clear();
        for (auto& [surface, joined] : bySurface)
        {
            Batches.push_back(Batch{surface, std::move(joined)});
        }
    }

    void ModSkin::Add(const Glb::Primitive& primitive, int firstJoint, int fallback)
    {
        const auto first = static_cast<int>(_vertices.size());
        for (size_t v = 0; v < primitive.Positions.size(); v++)
        {
            _vertices.push_back(ModelSwap::ToMdk(primitive.Positions[v]));
            _influences.push_back(Known(primitive.Skin.empty() ? Influence{} : primitive.Skin[v], firstJoint, fallback));
        }

        Uvs.insert(Uvs.end(), primitive.Uvs.begin(), primitive.Uvs.end());
        Batch batch{primitive.Material, {}};
        for (const auto i : primitive.Indices)
        {
            batch.Corners.push_back(first + i);
        }

        Batches.push_back(std::move(batch));
    }

    ModSkin::Influence ModSkin::Known(Influence influence, int firstJoint, int fallback) const
    {
        auto sum = 0.f;
        for (auto k = 0; k < Glb::Influences; k++)
        {
            influence.Joints[k] += firstJoint;
            if (_joints[influence.Joints[k]].Part == NoPart || influence.Weights[k] <= 0.f)
            {
                influence.Joints[k] = fallback;
                influence.Weights[k] = 0.f;
            }

            sum += influence.Weights[k];
        }

        if (sum <= 0.f)
        {
            influence.Weights[0] = 1.f;
            return influence;
        }

        for (auto& w : influence.Weights)
        {
            w /= sum;
        }

        return influence;
    }

    const std::vector<Vector3>& ModSkin::Pose(const std::vector<std::vector<Vector3>>& pose)
    {
        for (size_t p = 0; p < _fits.size(); p++)
        {
            _partMoves[p] = _fits[p].Fit(pose[p]);
        }

        for (size_t j = 0; j < _joints.size(); j++)
        {
            const auto part = _joints[j].Part;
            _moves[j] = part == NoPart ? Matrix4x4::Identity() : _joints[j].ToRest * _partMoves[part];
        }

        for (size_t v = 0; v < _vertices.size(); v++)
        {
            auto sum = Vector3::Zero();
            for (auto k = 0; k < Glb::Influences; k++)
            {
                const auto weight = _influences[v].Weights[k];
                if (weight > 0.f)
                {
                    sum += Vector3::Transform(_vertices[v], _moves[_influences[v].Joints[k]]) * weight;
                }
            }

            _posed[v] = sum;
        }

        return _posed;
    }

    Matrix4x4 ModSkin::ToMdk(const Matrix4x4& gltf)
    {
        // Row vectors: MDK's axes in glTF (x, z, -y), the transform, then back (x, -z, y).
        static constexpr Matrix4x4 toGltf{1.f, 0.f, 0.f, 0.f, 0.f, 0.f, -1.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 0.f, 1.f};
        static constexpr Matrix4x4 toMdk{1.f, 0.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, -1.f, 0.f, 0.f, 0.f, 0.f, 0.f, 1.f};
        return toGltf * gltf * toMdk;
    }
}
