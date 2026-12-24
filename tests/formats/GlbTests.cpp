#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "formats/Glb.h"
#include "formats/Png.h"

using namespace Mdk;
using namespace Mdk::Formats;

// glTF binary (.glb): the subset mods use (named mesh nodes, positions, UVs, indices, a
// base colour or an embedded PNG per material) reads back what Glb::Write wrote, and a
// file written by hand (another exporter's layout: u16 indices, node transforms, a hierarchy) reads.

namespace
{
    template <typename T>
    void Append(std::vector<byte>& bytes, T value)
    {
        byte raw[sizeof(T)];
        std::memcpy(raw, &value, sizeof(T));
        bytes.insert(bytes.end(), raw, raw + sizeof(T));
    }

    void AppendText(std::vector<byte>& bytes, const std::string& text) { bytes.insert(bytes.end(), text.begin(), text.end()); }

    Glb::Scene Triangle()
    {
        auto png = Png::Encode(1, 1, std::vector<byte>{10, 20, 30, 255}, Png::Channels::Rgba);
        Glb::Primitive primitive{{{0, 0, 0}, {1, 0, 0}, {0, 1, 2}}, {{0, 0}, {1, 0}, {0, 1}}, {0, 1, 2}, 0};
        Glb::Primitive flat{{{5, 5, 5}, {6, 5, 5}, {5, 6, 5}}, {{0, 0}, {0, 0}, {0, 0}}, {0, 2, 1}, 1};
        return Glb::Scene{
            {Glb::Mesh{"HEAD", {primitive, flat}}},
            {Glb::Material{"WALL", Vector4::One(), png}, Glb::Material{"PEN_12", Vector4(0.5f, 0.25f, 1.0f, 1.0f), std::nullopt}}};
    }

    // A GLB of a JSON chunk and a BIN chunk.
    std::vector<byte> Pack(const std::string& json, const std::vector<byte>& bin)
    {
        std::vector<byte> text(json.begin(), json.end());
        while (text.size() % 4 != 0)
        {
            text.push_back(' ');
        }

        std::vector<byte> file;
        AppendText(file, "glTF");
        Append(file, 2u);
        Append(file, static_cast<uint>(12 + 8 + text.size() + (bin.empty() ? 0 : 8 + bin.size())));
        Append(file, static_cast<uint>(text.size()));
        AppendText(file, "JSON");
        file.insert(file.end(), text.begin(), text.end());
        if (!bin.empty())
        {
            Append(file, static_cast<uint>(bin.size()));
            file.insert(file.end(), {'B', 'I', 'N', 0});
            file.insert(file.end(), bin.begin(), bin.end());
        }

        uint length;
        std::memcpy(&length, file.data() + 8, sizeof(uint));
        CHECK(file.size() == length);
        return file;
    }
}

TEST_CASE("GlbTests.RoundTrips")
{
    auto scene = Triangle();

    auto read = Glb::Read(Glb::Write(scene));

    REQUIRE(read.Meshes.size() == 1);
    auto& mesh = read.Meshes[0];
    CHECK("HEAD" == mesh.Name);
    REQUIRE(2 == mesh.Primitives.size());
    for (auto i = 0; i < 2; i++)
    {
        CHECK(scene.Meshes[0].Primitives[i].Positions == mesh.Primitives[i].Positions);
        CHECK(scene.Meshes[0].Primitives[i].Uvs == mesh.Primitives[i].Uvs);
        CHECK(scene.Meshes[0].Primitives[i].Indices == mesh.Primitives[i].Indices);
        CHECK(scene.Meshes[0].Primitives[i].Material == mesh.Primitives[i].Material);
    }

    CHECK("WALL" == read.Materials[0].Name);
    CHECK(scene.Materials[0].Png == read.Materials[0].Png);
    CHECK("PEN_12" == read.Materials[1].Name);
    CHECK(!read.Materials[1].Png.has_value());
    CHECK(Vector4(0.5f, 0.25f, 1.0f, 1.0f) == read.Materials[1].Colour);
}

// A root node scaled 2 with a child moved 10 along x: the child's mesh comes out in the
// scene's space; u16 indices; no UVs (zero); no material (-1, white).
TEST_CASE("GlbTests.ReadsAnotherExportersFile")
{
    std::vector<byte> bin;
    for (auto v : {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f})
    {
        Append(bin, v);
    }

    for (ushort i : {0, 1, 2})
    {
        Append(bin, i);
    }

    bin.insert(bin.end(), {0, 0});
    const std::string json = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
 "nodes":[{"name":"root","scale":[2,2,2],"children":[1]},{"name":"ARM","translation":[10,0,0],"mesh":0}],
 "meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1}]}],
 "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
              {"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}],
 "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":6}],
 "buffers":[{"byteLength":44}]})";

    auto scene = Glb::Read(Pack(json, bin));

    REQUIRE(scene.Meshes.size() == 1);
    auto& mesh = scene.Meshes[0];
    CHECK("ARM" == mesh.Name);
    REQUIRE(mesh.Primitives.size() == 1);
    auto& primitive = mesh.Primitives[0];
    CHECK(std::vector<Vector3>{{20, 0, 0}, {22, 0, 0}, {20, 2, 0}} == primitive.Positions);
    CHECK(std::vector<int>{0, 1, 2} == primitive.Indices);
    for (auto& uv : primitive.Uvs)
    {
        CHECK(Vector2::Zero() == uv);
    }

    CHECK(-1 == primitive.Material);
}

namespace
{
    // A triangle on a skin of two joints: ARM's node 10 along x with an inverse bind of -4, HEAD's at 0.
    // `from` in its JSON becomes `to`.
    std::vector<byte> SkinnedFile(byte lastJoint, const std::string& from = "", const std::string& to = "",
        const std::string& from2 = "", const std::string& to2 = "")
    {
        std::vector<byte> bin;
        for (auto v : {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f})
        {
            Append(bin, v);
        }

        bin.insert(bin.end(), {0, 0, 0, 0, 1, 0, 0, 0, 0, lastJoint, 0, 0});
        bin.insert(bin.end(), {255, 0, 0, 0, 255, 0, 0, 0, 51, 204, 0, 0});
        for (auto x : {-4.0f, 0.0f})
        {
            for (auto v : {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, x, 0.0f, 0.0f, 1.0f})
            {
                Append(bin, v);
            }
        }

        std::string json = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0,2]}],
 "nodes":[{"name":"rig","children":[1,3]},{"name":"ARM","translation":[10,0,0]},
          {"name":"KURT","translation":[99,0,0],"mesh":0,"skin":0},{"name":"HEAD"}],
 "skins":[{"joints":[1,3],"inverseBindMatrices":3}],
 "meshes":[{"primitives":[{"attributes":{"POSITION":0,"JOINTS_0":1,"WEIGHTS_0":2}}]}],
 "accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3"},
              {"bufferView":1,"componentType":5121,"count":3,"type":"VEC4"},
              {"bufferView":2,"componentType":5121,"normalized":true,"count":3,"type":"VEC4"},
              {"bufferView":3,"componentType":5126,"count":2,"type":"MAT4"}],
 "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":12},
                {"buffer":0,"byteOffset":48,"byteLength":12},{"buffer":0,"byteOffset":60,"byteLength":128}],
 "buffers":[{"byteLength":188}]})";
        for (const auto& [old, changed] : {std::pair(from, to), std::pair(from2, to2)})
        {
            REQUIRE(json.find(old) != std::string::npos);
            json.replace(json.find(old), old.size(), changed);
        }

        return Pack(json, bin);
    }
}

// A skin: the joints' names and ways to the pose, each vertex's shares; the skinned node's own
// transform doesn't count.
TEST_CASE("GlbTests.ReadsSkins")
{
    auto scene = Glb::Read(SkinnedFile(1));

    REQUIRE(scene.Meshes.size() == 1);
    auto& mesh = scene.Meshes[0];
    REQUIRE(mesh.Joints.size() == 2);
    CHECK("ARM" == mesh.Joints[0].Name);
    CHECK("HEAD" == mesh.Joints[1].Name);
    CHECK(Vector3(7, 0, 0) == Vector3::Transform(Vector3(1, 0, 0), mesh.Joints[0].ToPose));
    auto& primitive = mesh.Primitives[0];
    CHECK(Vector3(1, 0, 0) == primitive.Positions[1]);
    REQUIRE(primitive.Skin.size() == 3);
    CHECK(1 == primitive.Skin[1].Joints[0]);
    CHECK(0.2f == doctest::Approx(primitive.Skin[2].Weights[0]));
    CHECK(0.8f == doctest::Approx(primitive.Skin[2].Weights[1]));
}

namespace
{
    // SkinnedFile with ARM moving from (0, 1, 0) to the middle in a second (numbers of the bind matrices).
    std::vector<byte> MovingFile(const std::string& from = "\"LINEAR\"", const std::string& to = "\"LINEAR\"")
    {
        std::string clip = R"("animations":[{"name":"K_RUN","channels":[{"sampler":0,"target":{"node":1,"path":"translation"}}],
 "samplers":[{"input":4,"output":5,"interpolation":"LINEAR"}]}],
 "buffers":)";
        clip.replace(clip.find(from), from.size(), to);
        return SkinnedFile(1, R"("count":2,"type":"MAT4"}])", R"("count":2,"type":"MAT4"},
              {"bufferView":3,"byteOffset":16,"componentType":5126,"count":2,"type":"SCALAR"},
              {"bufferView":3,"byteOffset":16,"componentType":5126,"count":2,"type":"VEC3"}])", "\"buffers\":", clip);
    }
}

// An animation: the joints' ways to each frame's pose, FramesPerSecond of them a second and the last.
TEST_CASE("GlbTests.ReadsClips")
{
    auto scene = Glb::Read(MovingFile());

    auto& mesh = scene.Meshes[0];
    REQUIRE(mesh.Clips.size() == 1);
    auto& clip = mesh.Clips[0];
    CHECK("K_RUN" == clip.Name);
    REQUIRE(clip.Poses.size() == Glb::FramesPerSecond + 1);
    REQUIRE(clip.Poses[0].size() == 2);
    CHECK(Vector3(-3, 1, 0) == Vector3::Transform(Vector3(1, 0, 0), clip.Poses[0][0]));
    CHECK(Vector3(-3, 0.5f, 0) == Vector3::Transform(Vector3(1, 0, 0), clip.Poses[Glb::FramesPerSecond / 2][0]));
    CHECK(Vector3(-3, 0, 0) == Vector3::Transform(Vector3(1, 0, 0), clip.Poses.back()[0]));
    // HEAD isn't animated: it stays.
    CHECK(mesh.Joints[1].ToPose == clip.Poses[5][1]);

    auto stepped = Glb::Read(MovingFile("\"LINEAR\"", "\"STEP\""));
    CHECK(Vector3(-3, 1, 0) == Vector3::Transform(Vector3(1, 0, 0), stepped.Meshes[0].Clips[0].Poses[12][0]));
}

TEST_CASE("GlbTests.RefusesBrokenClips")
{
    CHECK_THROWS_AS(Glb::Read(MovingFile("\"LINEAR\"", "\"CUBICSPLINE\"")), InvalidDataException);
    CHECK_THROWS_AS(Glb::Read(MovingFile("\"node\":1", "\"node\":9")), InvalidDataException);
    CHECK_THROWS_AS(Glb::Read(MovingFile("\"sampler\":0", "\"sampler\":7")), InvalidDataException);
    CHECK_THROWS_AS(Glb::Read(MovingFile("\"output\":5", "\"output\":0")), InvalidDataException);
    // Times that don't rise: the bind matrix's 1, 0.
    CHECK_THROWS_AS(Glb::Read(MovingFile("\"input\":4", "\"input\":3")), InvalidDataException);
    CHECK_THROWS_AS(Glb::Read(MovingFile("K_RUN", std::string(5000, 'A'))), InvalidDataException);
}

namespace
{
    // MovingFile with `from` in its JSON replaced, its two keys at 0 and `end` seconds.
    std::vector<byte> CraftedClip(const std::string& from, const std::string& to, float end)
    {
        constexpr auto JsonAt = 20;
        constexpr auto BinSize = 188;
        const auto file = MovingFile();
        std::string json(file.begin() + JsonAt, file.end() - BinSize - 8);
        const std::string times = R"("byteOffset":16,"componentType":5126,"count":2,"type":"SCALAR")";
        const std::string last = R"("byteOffset":120,"componentType":5126,"count":2,"type":"SCALAR")";
        for (const auto& [old, changed] : {std::pair(times, last), std::pair(from, to)})
        {
            REQUIRE(json.find(old) != std::string::npos);
            json.replace(json.find(old), old.size(), changed);
        }

        // The keys lie over the bind matrices' last two numbers.
        std::vector<byte> bin(file.end() - BinSize, file.end() - 2 * sizeof(float));
        Append(bin, 0.f);
        Append(bin, end);
        return Pack(json, bin);
    }
}

// A key at 1e38 s: past what a frame's number holds.
TEST_CASE("GlbTests.RefusesClipsBeyondNumbers")
{
    CHECK_THROWS_AS(Glb::Read(CraftedClip("K_RUN", "K_RUN", 1e38f)), InvalidDataException);
}

// An animated node outside the scene, its numbers nested 200,000 deep: copied, they'd overflow the stack.
TEST_CASE("GlbTests.OutlivesNestedNodes")
{
    constexpr auto Depth = 200000;
    const std::string node = R"({"name":"HEAD"}],)";
    const auto nested = R"({"name":"HEAD"},{"translation":)" + std::string(Depth, '[') + std::string(Depth, ']') + "}],";
    auto file = CraftedClip(node, nested, 1.f);
    const std::string target = "\"node\":1";
    const auto at = std::search(file.begin(), file.end(), target.begin(), target.end());
    REQUIRE(at != file.end());
    *(at + static_cast<std::ptrdiff_t>(target.size()) - 1) = '4';
    CHECK_THROWS_AS(Glb::Read(file), InvalidDataException);
}

// One node listed by the scene many times: sought once, not for each frame of a clip.
TEST_CASE("GlbTests.ReadsRepeatedRootsOnce")
{
    std::string roots = "[0,2";
    for (auto i = 0; i < 300000; i++)
    {
        roots += ",0";
    }

    const auto file = CraftedClip("[0,2]", roots + "]", 40.f);
    const auto start = std::chrono::steady_clock::now();
    CHECK(Glb::Read(file).Meshes.size() == 1);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(4));
}

TEST_CASE("GlbTests.RefusesJointsOutOfRange")
{
    CHECK_THROWS_AS(Glb::Read(SkinnedFile(2)), InvalidDataException);
}

// A mod's file may come from anyone: a small one mustn't unfold into endless memory or work.
TEST_CASE("GlbTests.RefusesEndlessSkins")
{
    std::string joints = "[1";
    for (auto i = 0; i < 2000; i++)
    {
        joints += ",3";
    }

    CHECK_THROWS_AS(Glb::Read(SkinnedFile(1, "[1,3],", joints + "],")), InvalidDataException);
    CHECK_THROWS_AS(Glb::Read(SkinnedFile(1, "\"ARM\"", "\"" + std::string(5000, 'A') + "\"")), InvalidDataException);
}

TEST_CASE("GlbTests.RefusesEndlessTriangles")
{
    // 30,000 corners at one point, drawn by 300 primitives.
    const std::vector<byte> bin(30012);
    std::string primitives = R"({"attributes":{"POSITION":0},"indices":1})";
    const auto one = primitives;
    for (auto i = 1; i < 300; i++)
    {
        primitives += "," + one;
    }

    const auto json = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"name":"ARM","mesh":0}],
 "meshes":[{"primitives":[)" + primitives + R"(]}],
 "accessors":[{"bufferView":0,"componentType":5126,"count":1,"type":"VEC3"},
              {"bufferView":0,"byteOffset":12,"componentType":5121,"count":30000,"type":"SCALAR"}],
 "bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":30012}],"buffers":[{"byteLength":30012}]})";
    CHECK_THROWS_AS(Glb::Read(Pack(json, bin)), InvalidDataException);
}

// A rig over many part nodes: each names the same skin.
TEST_CASE("GlbTests.ReadsOneSkinOnManyNodes")
{
    std::string joints = "[1,3";
    for (auto i = 0; i < 98; i++)
    {
        joints += ",3";
    }

    std::string nodes = R"("name":"HEAD"})";
    std::string roots = "[0,2";
    for (auto i = 4; i < 34; i++)
    {
        nodes += R"(,{"mesh":0,"skin":0})";
        roots += "," + std::to_string(i);
    }

    auto file = SkinnedFile(1, R"("name":"HEAD"}],
 "skins":[{"joints":[1,3],)", nodes + R"(],"skins":[{"joints":)" + joints + "],", R"("nodes":[0,2])", "\"nodes\":" + roots + "]");
    CHECK(Glb::Read(file).Meshes.size() == 31);
}

TEST_CASE("GlbTests.RefusesEndlessNames")
{
    auto scene = Triangle();
    scene.Meshes[0].Name = std::string(5000, 'A');
    CHECK_THROWS_AS(Glb::Read(Glb::Write(scene)), InvalidDataException);
}

// Weights past 1 (here 255, not normalized) and joints placed beyond numbers.
TEST_CASE("GlbTests.RefusesWildSkins")
{
    CHECK_THROWS_AS(Glb::Read(SkinnedFile(1, "\"normalized\":true,", "")), InvalidDataException);
    CHECK_THROWS_AS(Glb::Read(SkinnedFile(1, "[10,0,0]", "[1e38,0,0],\"scale\":[1e38,1,1]")), InvalidDataException);
}

TEST_CASE("GlbTests.RefusesPointsBeyondNumbers")
{
    auto scene = Triangle();
    constexpr auto Marker = 1234.5f;
    constexpr auto Nan = std::numeric_limits<float>::quiet_NaN();
    scene.Meshes[0].Primitives[0].Positions[1].Y = Marker;
    auto file = Glb::Write(scene);
    std::vector<byte> marker;
    Append(marker, Marker);
    const auto at = std::search(file.begin(), file.end(), marker.begin(), marker.end());
    REQUIRE(at != file.end());
    std::memcpy(&*at, &Nan, sizeof(Nan));
    CHECK_THROWS_AS(Glb::Read(file), InvalidDataException);
}

TEST_CASE("GlbTests.RefusesOtherFiles")
{
    std::string text = "not a glb file at all";
    CHECK_THROWS_AS(Glb::Read(std::vector<byte>(text.begin(), text.end())), InvalidDataException);
    CHECK_THROWS_AS(Glb::Read(Pack(R"({"asset":{"version":"1.0"}})", {})), InvalidDataException);
}

// Crafted files (a mod from the internet) are refused, never a crash: a chunk's
// length near the end of the int, offsets that overflow, indices past the arrays.
TEST_CASE("GlbTests.RefusesCraftedFiles")
{
    auto chunk = Pack(R"({"asset":{"version":"2.0"}})", {});
    uint huge = 0x7FFFFFFF - 8;
    std::memcpy(chunk.data() + 12, &huge, sizeof(uint));
    CHECK_THROWS_AS(Glb::Read(chunk), InvalidDataException);

    const std::string views = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],
 "meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
 "accessors":[{"bufferView":0,"byteOffset":2147483000,"componentType":5126,"count":3,"type":"VEC3"}],
 "bufferViews":[{"buffer":0,"byteOffset":2147483000,"byteLength":2000}]})";
    CHECK_THROWS_AS(Glb::Read(Pack(views, std::vector<byte>(36))), InvalidDataException);

    const std::string missing = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":5}]})";
    CHECK_THROWS_AS(Glb::Read(Pack(missing, {})), InvalidDataException);

    const std::string big = R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":1e20}]})";
    CHECK_THROWS_AS(Glb::Read(Pack(big, {})), InvalidDataException);
}
