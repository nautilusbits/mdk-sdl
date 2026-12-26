#include "game/mods/ModSkin.h"

#include <algorithm>
#include <map>

#include "game/Angles.h"
#include "game/mods/ModCatalog.h"

namespace Mdk::Game::Mods
{
    using Formats::Glb;

    std::shared_ptr<ModSkin> ModSkin::Of(const Glb::Scene& scene, const Formats::Model& model, std::vector<std::string>& unknown,
        BlockCache* blocks)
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

        skin->Finish(scene, blocks);
        return skin;
    }

    std::shared_ptr<ModSkin> ModSkin::Of(const Glb::Scene& scene, BlockCache* blocks)
    {
        auto skin = std::make_shared<ModSkin>();
        for (const auto& mesh : scene.Meshes)
        {
            // Meshes of another skin have the same animations: one after another's joints.
            if (mesh.Joints.empty())
            {
                continue;
            }

            const auto first = static_cast<int>(skin->_joints.size());
            for (const auto& j : mesh.Joints)
            {
                Matrix4x4 toMesh;
                const auto toRest = ToMdk(j.ToPose);
                skin->_joints.push_back(Joint{0, toRest});
                if (Matrix4x4::Invert(ToMdk(j.Bind), toMesh))
                {
                    skin->_points.emplace(j.Name, std::pair{static_cast<int>(skin->_joints.size()) - 1, toMesh.Translation()});
                }
            }

            for (const auto& clip : mesh.Clips)
            {
                auto& frames = skin->_clips[clip.Name];
                frames.resize(std::max(frames.size(), clip.Poses.size()));
                for (size_t f = 0; f < clip.Poses.size(); f++)
                {
                    for (const auto& toPose : clip.Poses[f])
                    {
                        frames[f].push_back(ToMdk(toPose));
                    }
                }
            }

            for (const auto& primitive : mesh.Primitives)
            {
                skin->Add(primitive, first, first);
            }
        }

        // Animations of one name twice, or of some meshes only, don't fit; empty ones have no pose.
        std::erase_if(skin->_clips, [&](const auto& clip)
        {
            return clip.second.empty() || std::any_of(clip.second.begin(), clip.second.end(), [&](const auto& f) { return f.size() != skin->_joints.size(); });
        });
        if (skin->_vertices.empty() || skin->_clips.empty())
        {
            return nullptr;
        }

        skin->Finish(scene, blocks);
        // No triangle: he'd be invisible.
        return skin->Batches.empty() ? nullptr : skin;
    }

    void ModSkin::Finish(const Glb::Scene& scene, BlockCache* blocks)
    {
        // A primitive without a material takes the white one at the end.
        Surfaces = ModelSwap::SurfacesOf(scene, ModelSwap::MaxImageBytes, blocks);
        Surfaces.push_back(ModelSwap::Surface{"", Vector4::One(), std::nullopt});
        Join(static_cast<int>(Surfaces.size()) - 1);
        _partMoves.resize(_fits.size());
        _moves.resize(_joints.size());
        _posed.resize(_vertices.size());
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

        return Blend();
    }

    const std::vector<Vector3>& ModSkin::Pose(const std::string& clip, float frame)
    {
        return Pose(Mix{.Clip = clip, .Frame = frame});
    }

    const std::vector<Vector3>& ModSkin::Pose(const Mix& mix)
    {
        const auto& clip = _clips.at(mix.Clip);
        const auto* other = mix.OtherShare > 0.f ? &_clips.at(mix.Other) : nullptr;
        const auto fades = mix.KeptShare > 0.f && !_kept.empty();
        for (size_t j = 0; j < _joints.size(); j++)
        {
            auto way = Way(clip, mix.Frame, j);
            if (other != nullptr)
            {
                way = Matrix4x4::Lerp(way, Way(*other, mix.Frame, j), mix.OtherShare);
            }

            _moves[j] = fades ? Matrix4x4::Lerp(way, _kept[j], mix.KeptShare) : way;
        }

        _untipped = _moves;
        for (const auto& turn : mix.Turns)
        {
            Tip(turn);
        }

        return Blend();
    }

    void ModSkin::Tip(const Turn& turn)
    {
        const auto about = At(turn.About);
        if (!about || turn.Down == 0.f)
        {
            return;
        }

        const auto way = Matrix4x4::CreateTranslation(*about * -1.f) * Matrix4x4::CreateRotationY(DegreesToRadians(turn.Down))
            * Matrix4x4::CreateTranslation(*about);
        for (const auto* name : turn.Joints)
        {
            const auto [first, last] = _points.equal_range(name);
            for (auto found = first; found != last; ++found)
            {
                _moves[found->second.first] = _moves[found->second.first] * way;
            }
        }
    }

    Matrix4x4 ModSkin::Way(const Clip& clip, float frame, size_t joint)
    {
        const auto last = static_cast<float>(clip.size() - 1);
        const auto at = frame > 0.f ? std::min(frame, last) : 0.f;
        const auto from = static_cast<size_t>(at);
        const auto to = std::min(from + 1, clip.size() - 1);
        return Matrix4x4::Lerp(clip[from][joint], clip[to][joint], at - static_cast<float>(from));
    }

    std::optional<Vector3> ModSkin::At(const std::string& joint) const
    {
        // The first skin's.
        const auto [found, last] = _points.equal_range(joint);
        if (found == last)
        {
            return std::nullopt;
        }

        const auto& [index, point] = found->second;
        return Vector3::Transform(point, _moves[index]);
    }

    const std::vector<Vector3>& ModSkin::Blend()
    {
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
