#pragma once

#include <array>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "core/DotNet.h"
#include "core/Numerics.h"

namespace Mdk::Formats
{
    // glTF 2.0 binary files (.glb), the subset mods use: named nodes with triangle meshes
    // (positions, first UVs, indices), skins, animations, materials of a base colour and an embedded PNG. Read: node
    // transforms (matrix or TRS, parents' included) are applied, normals and the rest ignored; written:
    // one node per mesh, no transform, no skin. Coordinates stay glTF's (Y up); callers convert.
    //   "glTF" u32 version 2, u32 length │ u32 length "JSON" text │ u32 length "BIN\0" data   (little-endian, 4-aligned)
    //   node ─► mesh ─► primitives ─► accessors (POSITION, TEXCOORD_0, indices) ─► bufferViews ─► BIN
    //                              └► material ─► pbrMetallicRoughness: baseColorFactor, baseColorTexture ─► image (PNG in a bufferView)
    struct Glb
    {
        // A material: its name, base colour (linear RGBA as written) and PNG, if any.
        struct Material
        {
            std::string Name;
            Vector4 Colour;
            std::optional<std::vector<byte>> Png;

            bool operator==(const Material&) const = default;
        };

        // The most a file may hold, all its nodes together: small files mustn't unfold into endless
        // memory or work (shared accessors, images, a skin on many nodes). Refused past it.
        // Elements read: positions, UVs, indices, joints, weights.
        static constexpr size_t MaxElements = 8'000'000;
        static constexpr size_t MaxMeshes = 16'384;
        static constexpr size_t MaxPngBytes = size_t{1} << 29;
        // A skin's joints, and all meshes' (each has its skin's).
        static constexpr size_t MaxJoints = 1024;
        static constexpr size_t MaxJointUses = 65'536;
        // A joint's or a mesh's name.
        static constexpr size_t MaxName = 256;

        // A vertex's joints (indices into the mesh's) and how much each moves it.
        static constexpr int Influences = 4;

        struct Influence
        {
            std::array<int, Influences> Joints{};
            std::array<float, Influences> Weights{};

            bool operator==(const Influence&) const = default;
        };

        // A skin's joint: its node's name, and the way from the mesh to the pose the file's nodes stand in.
        //   mesh point ─► inverse bind matrix ─► joint's node, in the scene
        struct Joint
        {
            std::string Name;
            Matrix4x4 ToPose;
            // The first half: the mesh point as the joint sees it.
            Matrix4x4 Bind = Matrix4x4::Identity();

            bool operator==(const Joint&) const = default;
        };

        // An animation: per frame, each joint's way from the mesh to the pose (as Joint.ToPose).
        //   frame k ─► the file's second k / FramesPerSecond; the last frame is at its end
        static constexpr int FramesPerSecond = 24;
        static constexpr size_t MaxClips = 256;
        static constexpr size_t MaxClipFrames = 1000;

        struct Clip
        {
            std::string Name;
            std::vector<std::vector<Matrix4x4>> Poses;

            bool operator==(const Clip&) const = default;
        };

        // Triangles of one material (-1: none).
        struct Primitive
        {
            std::vector<Vector3> Positions;
            std::vector<Vector2> Uvs;
            std::vector<int> Indices;
            int Material = -1;
            // Per vertex; empty without a skin.
            std::vector<Influence> Skin;

            bool operator==(const Primitive&) const = default;
        };

        // A node's mesh, named after the node (else the mesh). With joints (a skin) its points stay
        // the file's own: glTF ignores a skinned node's transform.
        struct Mesh
        {
            std::string Name;
            std::vector<Primitive> Primitives;
            std::vector<Joint> Joints;
            std::vector<Clip> Clips = {};

            bool operator==(const Mesh&) const = default;
        };

        struct Scene
        {
            std::vector<Mesh> Meshes;
            std::vector<Glb::Material> Materials;

            bool operator==(const Scene&) const = default;
        };

        // A file's meshes; InvalidDataException for any broken one (a mod's
        // file is untrusted: indices past the arrays, numbers out of range).
        static Scene Read(std::span<const byte> bytes);

        // A scene as a GLB: per mesh a node of its name; positions, UVs and u32 indices per
        // primitive; each material's PNG embedded; both faces shown.
        static std::vector<byte> Write(const Scene& scene);

    private:
        static constexpr uint Magic = 0x46546C67;
        static constexpr uint Version = 2;
        static constexpr uint JsonChunk = 0x4E4F534A;
        static constexpr uint BinChunk = 0x004E4942;
        static constexpr int HeaderSize = 12;
        static constexpr int ChunkHeader = 8;
        static constexpr int Alignment = 4;

        // Accessor component types.
        static constexpr int UnsignedByte = 5121;
        static constexpr int UnsignedShort = 5123;
        static constexpr int UnsignedInt = 5125;
        static constexpr int Float = 5126;

        static constexpr int Triangles = 4;
        static constexpr int ArrayBuffer = 34962;
        static constexpr int ElementArrayBuffer = 34963;
        static constexpr const char* PngType = "image/png";

        // A file's accessors and nodes over its BIN chunk.
        class Reader;

        static Scene Parse(std::span<const byte> bytes);

        // The JSON chunk and the BIN chunk (empty when absent).
        static std::pair<std::vector<byte>, std::vector<byte>> Chunks(std::span<const byte> bytes);

        // The header and both chunks, the JSON padded with spaces, the BIN with zeros.
        static std::vector<byte> Pack(const std::vector<byte>& json, const std::vector<byte>& bin);

        static int Aligned(int length);
    };
}
