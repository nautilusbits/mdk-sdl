#pragma once

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/Numerics.h"
#include "formats/Glb.h"
#include "formats/Model.h"
#include "game/mods/ModCatalog.h"
#include "game/mods/ModelSwap.h"
#include "game/mods/PartFit.h"

namespace Mdk::Game::Mods
{
    // A mod's whole model over an original's parts: one mesh whose joints are named as the parts, so
    // it bends where ModelSwap's separate parts would gape. Each part's move from its rest pose
    // (PartFit) moves its joint; a vertex mixes up to four. The file's nodes stand in the original's
    // rest pose. Meshes without a skin, named as a part, follow that part alone.
    //   mesh point ─► Joint.ToPose ─► the part's rest pose ─► PartFit ─► the frame's pose
    class ModSkin
    {
    public:
        // Triangles' corners (vertex indices) of one surface (an index into Surfaces): one draw.
        struct Batch
        {
            int Surface = 0;
            std::vector<int> Corners;
        };

        std::vector<ModelSwap::Surface> Surfaces;
        std::vector<Batch> Batches;
        std::vector<Vector2> Uvs;

        // The skin a scene makes for a model; null when nothing in it names a part. Joints and
        // nodes naming none are listed in `unknown`.
        static std::shared_ptr<ModSkin> Of(const Formats::Glb::Scene& scene, const Formats::Model& model,
            std::vector<std::string>& unknown, BlockCache* blocks = nullptr);

        // A model of its own: its joints move by the file's animations, no original's parts. The feet
        // are at the origin, facing +X. Null without a skin or an animation.
        static std::shared_ptr<ModSkin> Of(const Formats::Glb::Scene& scene, BlockCache* blocks = nullptr);

        // Whether an animation (any case) is in the file.
        bool Has(const std::string& clip) const { return _clips.contains(clip); }

        // The vertices in an animation's frame, between two for a fraction; past the last, the last.
        const std::vector<Vector3>& Pose(const std::string& clip, float frame);

        // Joints tipped forward (degrees, up: negative) about where one of them is in the pose.
        //    o──      o
        //    |    ─►  |╲
        struct Turn
        {
            std::span<const char* const> Joints;
            const char* About = "";
            float Down = 0.f;
        };

        // An animation's frame with a share of another's same frame, and of the pose kept by Keep.
        //   Clip ─(OtherShare)─ Other ─(KeptShare)─ the kept pose
        struct Mix
        {
            std::string Clip;
            float Frame = 0.f;
            std::string Other;
            float OtherShare = 0.f;
            float KeptShare = 0.f;
            // Then, in order, joints turned on (the arm after the view).
            std::vector<Turn> Turns;
        };

        const std::vector<Vector3>& Pose(const Mix& mix);

        // Keeps the last pose, its turns apart, to fade from it.
        void Keep() { _kept = _untipped; }

        // Where a joint is in the last pose; none without one of that name.
        std::optional<Vector3> At(const std::string& joint) const;

        // The vertices as the original's parts stand in a pose.
        const std::vector<Vector3>& Pose(const std::vector<std::vector<Vector3>>& pose);

    private:
        static constexpr int NoPart = -1;
        // Posed and sent to the GPU each frame: 200,000 triangles.
        static constexpr size_t MaxCorners = 600'000;
        static constexpr size_t MaxBatches = 256;

        // What moves a vertex: joints (indices into _joints) and their shares, 1 together.
        using Influence = Formats::Glb::Influence;

        struct Joint
        {
            int Part = 0;
            Matrix4x4 ToRest;
        };

        // Per frame, the joints' ways to the pose.
        using Clip = std::vector<std::vector<Matrix4x4>>;

        std::map<std::string, Clip, FolderLess> _clips;
        // Joints' own points on the mesh, by name (Of a scene alone); one of each skin that has it.
        std::multimap<std::string, std::pair<int, Vector3>, FolderLess> _points;
        std::vector<PartFit> _fits;
        std::vector<Joint> _joints;
        std::vector<Vector3> _vertices;
        std::vector<Influence> _influences;
        // The last pose's parts, joints and vertices (scratch).
        std::vector<Matrix4x4> _partMoves;
        std::vector<Matrix4x4> _moves;
        std::vector<Vector3> _posed;
        std::vector<Matrix4x4> _untipped;
        std::vector<Matrix4x4> _kept;

        // A glTF transform (Y up) between MDK coordinates (Z up).
        static Matrix4x4 ToMdk(const Matrix4x4& gltf);

        // Shares of the joints that name a part, 1 together; the first such joint's when none has any.
        Influence Known(Influence influence, int firstJoint, int fallback) const;

        // A joint's way in an animation's frame, between two for a fraction; past the last, the last.
        static Matrix4x4 Way(const Clip& clip, float frame, size_t joint);

        // Turns joints of the last pose on.
        void Tip(const Turn& turn);

        // The vertices moved by _moves.
        const std::vector<Vector3>& Blend();

        // The surfaces, and room for the poses.
        void Finish(const Formats::Glb::Scene& scene, BlockCache* blocks);

        // One batch per surface; `plain` for those without a material.
        void Join(int plain);

        void Add(const Formats::Glb::Primitive& primitive, int firstJoint, int fallback);
    };
}
