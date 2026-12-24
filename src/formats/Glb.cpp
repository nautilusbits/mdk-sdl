#include "formats/Glb.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

#include <json.hpp>

#include "formats/BinReader.h"

namespace Mdk::Formats
{
    namespace
    {
        using Json = nlohmann::json;
        using OrderedJson = nlohmann::ordered_json;

        // System.Text.Json's JsonElement reads over nlohmann: null stands for an undefined element.

        const Json* Get(const Json* element, const char* name)
        {
            if (element == nullptr || !element->is_object())
            {
                return nullptr;
            }

            auto found = element->find(name);
            return found == element->end() ? nullptr : &*found;
        }

        std::vector<const Json*> Array(const Json* element, const char* name)
        {
            std::vector<const Json*> items;
            auto* array = Get(element, name);
            if (array == nullptr || !array->is_array())
            {
                return items;
            }

            for (auto& item : *array)
            {
                items.push_back(&item);
            }

            return items;
        }

        // JsonElement.GetInt32: InvalidOperationException on a non-number, FormatException when
        // the number isn't an Int32 (fractions, exponents, out of range).
        int GetInt32(const Json& element)
        {
            if (!element.is_number())
            {
                throw InvalidOperationException("The requested operation requires an element of type 'Number'.");
            }

            if (element.is_number_unsigned())
            {
                auto value = element.get<std::uint64_t>();
                if (value > static_cast<std::uint64_t>(std::numeric_limits<int>::max()))
                {
                    throw FormatException("One of the identified items was in an invalid format.");
                }

                return static_cast<int>(value);
            }

            if (element.is_number_integer())
            {
                auto value = element.get<std::int64_t>();
                if (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max())
                {
                    throw FormatException("One of the identified items was in an invalid format.");
                }

                return static_cast<int>(value);
            }

            throw FormatException("One of the identified items was in an invalid format.");
        }

        float GetSingle(const Json& element)
        {
            if (!element.is_number())
            {
                throw InvalidOperationException("The requested operation requires an element of type 'Number'.");
            }

            return static_cast<float>(element.get<double>());
        }

        std::optional<int> Int(const Json* element, const char* name)
        {
            auto* number = Get(element, name);
            if (number == nullptr || !number->is_number())
            {
                return std::nullopt;
            }

            return GetInt32(*number);
        }

        std::optional<std::string> Text(const Json* element, const char* name)
        {
            auto* text = Get(element, name);
            if (text == nullptr || !text->is_string())
            {
                return std::nullopt;
            }

            return text->get<std::string>();
        }

        std::vector<float> Floats(const Json* element, const char* name)
        {
            std::vector<float> floats;
            for (auto* item : Array(element, name))
            {
                floats.push_back(GetSingle(*item));
            }

            return floats;
        }

        // Enumerable.ElementAt: ArgumentOutOfRangeException past the end.
        const Json* ElementAt(const std::vector<const Json*>& items, int index)
        {
            if (index < 0 || index >= static_cast<int>(items.size()))
            {
                throw ArgumentException("Index was out of range. Must be non-negative and less than the size of the collection. (Parameter 'index')");
            }

            return items[index];
        }

        // float written as Utf8JsonWriter does: the shortest text reading back the same float.
        double JsonFloat(float value)
        {
            if (!std::isfinite(value))
            {
                throw ArgumentException(".NET number values such as positive and negative infinity cannot be written as valid JSON.");
            }

            double shortest = value;
            Str::TryParseDouble(Str::FromFloat(value), shortest);
            return shortest;
        }

        void WriteUInt32(std::vector<byte>& bytes, int at, uint value) { std::memcpy(bytes.data() + at, &value, sizeof(uint)); }

        template <typename T>
        void Append(std::vector<byte>& bytes, T value)
        {
            byte raw[sizeof(T)];
            std::memcpy(raw, &value, sizeof(T));
            bytes.insert(bytes.end(), raw, raw + sizeof(T));
        }
    }

    class Glb::Reader
    {
    public:
        Reader(const Json& root, const std::vector<byte>& bin)
            : _root(root), _bin(bin), _nodes(Array(&root, "nodes")), _accessors(Array(&root, "accessors")),
              _bufferViews(Array(&root, "bufferViews")), _textures(Array(&root, "textures")), _images(Array(&root, "images")),
              _skins(Array(&root, "skins"))
        {
            Spend(_nodes.size());
            for (auto* node : _nodes)
            {
                _owns.emplace(node, OwnOf(*node));
            }

            Place();
        }

        // Nodes' own transforms in place of the file's.
        using Moved = std::unordered_map<const Json*, Matrix4x4>;

        // Every node under the scene's roots, with its transform to the scene.
        std::vector<std::pair<const Json*, Matrix4x4>> Nodes(const Moved& moved = {}) const
        {
            std::vector<std::pair<const Json*, Matrix4x4>> result;
            result.reserve(_tree.size());
            for (const auto& [node, parent] : _tree)
            {
                auto own = moved.find(node);
                auto world = own != moved.end() ? own->second : _owns.at(node).Local();
                result.emplace_back(node, parent == NoParent ? world : world * result[parent].second);
            }

            return result;
        }

        Glb::Primitive Primitive(const Json& primitive, const Matrix4x4& world) const
        {
            if (Int(&primitive, "mode").value_or(Triangles) != Triangles)
            {
                throw InvalidDataException("glTF primitive not of triangles");
            }

            auto* attributes = Get(&primitive, "attributes");
            auto position = Int(attributes, "POSITION");
            if (!position)
            {
                throw InvalidDataException("glTF primitive without POSITION");
            }

            // An empty primitive costs too.
            Spend(1);
            auto points = Vectors(*position, 3);
            std::vector<Vector3> positions(points.size());
            for (size_t i = 0; i < points.size(); i++)
            {
                positions[i] = Vector3::Transform(Vector3(points[i][0], points[i][1], points[i][2]), world);
                if (!IsFinite(positions[i]))
                {
                    throw InvalidDataException("glTF position beyond numbers");
                }
            }

            std::vector<Vector2> uvs(positions.size());
            if (auto texcoord = Int(attributes, "TEXCOORD_0"))
            {
                auto read = Vectors(*texcoord, 2);
                for (size_t i = 0; i < Math::Min(read.size(), uvs.size()); i++)
                {
                    uvs[i] = Vector2(read[i][0], read[i][1]);
                }
            }

            std::vector<int> indices;
            if (auto accessor = Int(&primitive, "indices"))
            {
                for (auto& v : Vectors(*accessor, 1))
                {
                    indices.push_back(ToInt(v[0]));
                }
            }
            else
            {
                for (size_t i = 0; i < positions.size(); i++)
                {
                    indices.push_back(static_cast<int>(i));
                }
            }

            auto outside = std::any_of(indices.begin(), indices.end(), [&](int i) { return i < 0 || i >= static_cast<int>(positions.size()); });
            if (outside || indices.size() % 3 != 0)
            {
                throw InvalidDataException("glTF indices out of range");
            }

            return Glb::Primitive{std::move(positions), std::move(uvs), std::move(indices), Int(&primitive, "material").value_or(-1), {}};
        }

        // A skin's joints, posed as the file's nodes stand.
        std::vector<Glb::Joint> Joints(int skinIndex, const std::unordered_map<const Json*, Matrix4x4>& placed) const
        {
            auto* skin = ElementAt(_skins, skinIndex);
            std::vector<std::vector<float>> binds;
            if (auto accessor = Int(skin, "inverseBindMatrices"))
            {
                binds = Vectors(*accessor, MatrixSize);
            }

            auto listed = Array(skin, "joints");
            if (listed.size() > Glb::MaxJoints)
            {
                throw InvalidDataException("glTF skin of too many joints");
            }

            // A skin without joints costs too, over many meshes and frames.
            Spend((listed.size() + 1) * NodeCost);
            std::vector<Glb::Joint> joints;
            for (auto* j : listed)
            {
                auto* node = ElementAt(_nodes, GetInt32(*j));
                auto at = placed.find(node);
                auto world = at != placed.end() ? at->second : Matrix4x4::Identity();
                auto bind = joints.size() < binds.size() ? ToMatrix(binds[joints.size()]) : Matrix4x4::Identity();
                auto name = Text(node, "name").value_or("");
                auto toPose = bind * world;
                if (name.size() > Glb::MaxName || !IsFinite(toPose))
                {
                    throw InvalidDataException("glTF joint out of bounds");
                }

                joints.push_back(Glb::Joint{std::move(name), toPose, bind});
            }

            return joints;
        }

        // Every node of each animation's frames, in the scene.
        struct Motion
        {
            std::string Name;
            std::vector<std::unordered_map<const Json*, Matrix4x4>> Frames;
        };

        std::vector<Motion> Motions() const
        {
            auto listed = Array(&_root, "animations");
            if (listed.size() > Glb::MaxClips)
            {
                throw InvalidDataException("glTF of too many animations");
            }

            std::vector<Motion> motions;
            for (auto* animation : listed)
            {
                auto name = Text(animation, "name").value_or("");
                if (name.size() > Glb::MaxName)
                {
                    throw InvalidDataException("glTF animation name too long");
                }

                auto tracks = Tracks(*animation);
                auto end = 0.f;
                for (auto& t : tracks)
                {
                    end = std::max(end, t.Times.back());
                }

                // Before rounding: a huge number has no whole one.
                const auto last = static_cast<double>(end) * Glb::FramesPerSecond;
                if (last > static_cast<double>(Glb::MaxClipFrames - 1))
                {
                    throw InvalidDataException("glTF animation too long");
                }

                const auto frames = std::llround(last) + 1;

                Motion motion{std::move(name), {}};
                for (auto f = 0; f < frames; f++)
                {
                    Spend((_nodes.size() + tracks.size()) * NodeCost);
                    auto placed = Nodes(At(tracks, static_cast<float>(f) / Glb::FramesPerSecond));
                    motion.Frames.emplace_back(placed.begin(), placed.end());
                }

                motions.push_back(std::move(motion));
            }

            return motions;
        }

        // Each vertex's joints and weights (JOINTS_0, WEIGHTS_0).
        std::vector<Glb::Influence> Skin(const Json& primitive, size_t vertices, int joints) const
        {
            auto* attributes = Get(&primitive, "attributes");
            auto jointsAt = Int(attributes, "JOINTS_0");
            auto weightsAt = Int(attributes, "WEIGHTS_0");
            if (!jointsAt || !weightsAt)
            {
                throw InvalidDataException("glTF skinned primitive without JOINTS_0 and WEIGHTS_0");
            }

            auto indices = Vectors(*jointsAt, Influences);
            auto weights = Vectors(*weightsAt, Influences);
            if (indices.size() != vertices || weights.size() != vertices)
            {
                throw InvalidDataException("glTF skin of another vertex count");
            }

            std::vector<Glb::Influence> skin(vertices);
            for (size_t v = 0; v < vertices; v++)
            {
                for (auto k = 0; k < Influences; k++)
                {
                    auto joint = ToInt(indices[v][k]);
                    auto weight = weights[v][k];
                    if (joint < 0 || joint >= joints || !(weight >= -WeightSlack && weight <= 1.f + WeightSlack))
                    {
                        throw InvalidDataException("glTF skin joint out of range");
                    }

                    skin[v].Joints[k] = joint;
                    skin[v].Weights[k] = weight;
                }
            }

            return skin;
        }

        Glb::Material Material(const Json& material) const
        {
            auto* pbr = Get(&material, "pbrMetallicRoughness");
            auto factor = Floats(pbr, "baseColorFactor");
            auto colour = factor.size() == 4 ? Vector4(factor[0], factor[1], factor[2], factor[3]) : Vector4::One();
            std::optional<std::vector<byte>> png;
            if (auto texture = Int(Get(pbr, "baseColorTexture"), "index"))
            {
                if (auto source = Int(ElementAt(_textures, *texture), "source"))
                {
                    png = Image(*ElementAt(_images, *source));
                }
            }

            return Glb::Material{Text(&material, "name").value_or(""), colour, std::move(png)};
        }

    private:
        static constexpr int MatrixSize = 16;
        // A node's frame against an element read.
        static constexpr size_t NodeCost = 8;
        // Exporters round weights.
        static constexpr float WeightSlack = 0.01f;

        const Json& _root;
        const std::vector<byte>& _bin;
        // The root's lists, made once: a file may ask for them millions of times.
        const std::vector<const Json*> _nodes;
        const std::vector<const Json*> _accessors;
        const std::vector<const Json*> _bufferViews;
        const std::vector<const Json*> _textures;
        const std::vector<const Json*> _images;
        const std::vector<const Json*> _skins;
        // Elements read so far.
        mutable size_t _elements = 0;

        // A node's own numbers, read once: a file may hold any amount of them.
        struct Own
        {
            std::vector<float> Matrix;
            std::vector<float> Scale;
            std::vector<float> Rotation;
            std::vector<float> Translation;

            // Its transform: the matrix, else scale, rotation, translation.
            Matrix4x4 Local() const
            {
                if (!Matrix.empty())
                {
                    return ToMatrix(Matrix);
                }

                const auto& s = Scale;
                const auto& r = Rotation;
                const auto& t = Translation;
                auto scale = !s.empty() ? Matrix4x4::CreateScale(s[0], s[1], s[2]) : Matrix4x4::Identity();
                auto rotation = !r.empty() ? Matrix4x4::CreateFromQuaternion(Quaternion(r[0], r[1], r[2], r[3])) : Matrix4x4::Identity();
                auto translation = !t.empty() ? Matrix4x4::CreateTranslation(t[0], t[1], t[2]) : Matrix4x4::Identity();
                return scale * rotation * translation;
            }
        };

        // A node of the scene, its parent's place in the tree before it.
        struct Placed
        {
            const Json* Node = nullptr;
            int Parent = NoParent;
        };

        static constexpr int NoParent = -1;

        std::unordered_map<const Json*, Own> _owns;
        // The scene's nodes, parents first.
        std::vector<Placed> _tree;

        static Own OwnOf(const Json& node)
        {
            return Own{Exactly(&node, "matrix", MatrixSize), Exactly(&node, "scale", 3), Exactly(&node, "rotation", 4), Exactly(&node, "translation", 3)};
        }

        // An array of `count` numbers; of another length, none.
        static std::vector<float> Exactly(const Json* node, const char* name, size_t count)
        {
            auto floats = Floats(node, name);
            return floats.size() == count ? floats : std::vector<float>{};
        }

        // Finds the scene's nodes once, each where it's first listed.
        void Place()
        {
            std::vector<std::pair<int, int>> stack;
            auto roots = Roots(_nodes);
            for (auto it = roots.rbegin(); it != roots.rend(); ++it)
            {
                stack.emplace_back(*it, NoParent);
            }

            std::unordered_set<int> seen;
            while (!stack.empty())
            {
                auto [index, parent] = stack.back();
                stack.pop_back();
                if (index < 0 || index >= static_cast<int>(_nodes.size()) || !seen.insert(index).second)
                {
                    continue;
                }

                auto* node = _nodes[index];
                const auto at = static_cast<int>(_tree.size());
                _tree.push_back(Placed{node, parent});
                auto children = Array(node, "children");
                for (auto it = children.rbegin(); it != children.rend(); ++it)
                {
                    stack.emplace_back(GetInt32(**it), at);
                }
            }
        }

        void Spend(size_t elements) const
        {
            _elements += elements;
            if (_elements > Glb::MaxElements)
            {
                throw InvalidDataException("glTF of too many vertices");
            }
        }

        static bool IsFinite(Vector3 v) { return std::isfinite(v.X) && std::isfinite(v.Y) && std::isfinite(v.Z); }

        static bool IsFinite(const Matrix4x4& m)
        {
            const auto corners = {Vector3::Zero(), Vector3(1, 0, 0), Vector3(0, 1, 0), Vector3(0, 0, 1)};
            // The fourth column too: turned to MDK's axes, it reaches the others.
            return std::isfinite(m.M14 + m.M24 + m.M34 + m.M44)
                && std::all_of(corners.begin(), corners.end(), [&](Vector3 corner) { return IsFinite(Vector3::Transform(corner, m)); });
        }

        // Column-major numbers: System.Numerics' row-vector layout.
        static Matrix4x4 ToMatrix(const std::vector<float>& m)
        {
            return Matrix4x4(m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15]);
        }

        // The default scene's nodes, else every node no other one holds.
        std::vector<int> Roots(const std::vector<const Json*>& nodes) const
        {
            std::vector<int> roots;
            auto scenes = Array(&_root, "scenes");
            if (!scenes.empty())
            {
                auto* scene = scenes[Math::Clamp(Int(&_root, "scene").value_or(0), 0, static_cast<int>(scenes.size()) - 1)];
                for (auto* n : Array(scene, "nodes"))
                {
                    roots.push_back(GetInt32(*n));
                }

                return roots;
            }

            std::unordered_set<int> children;
            for (auto* n : nodes)
            {
                for (auto* c : Array(n, "children"))
                {
                    children.insert(GetInt32(*c));
                }
            }

            for (auto i = 0; i < static_cast<int>(nodes.size()); i++)
            {
                if (!children.contains(i))
                {
                    roots.push_back(i);
                }
            }

            return roots;
        }

        // A node's animated number: its values at rising times.
        struct Track
        {
            const Json* Node = nullptr;
            std::string Path;
            bool Steps = false;
            std::vector<float> Times;
            std::vector<std::vector<float>> Values;

            // The value at a time; before the first and past the last, theirs.
            std::vector<float> At(float time) const
            {
                auto next = static_cast<size_t>(std::upper_bound(Times.begin(), Times.end(), time) - Times.begin());
                if (next == 0 || next == Times.size() || Steps)
                {
                    return Values[next == 0 ? 0 : next - 1];
                }

                auto share = (time - Times[next - 1]) / (Times[next] - Times[next - 1]);
                auto value = Values[next - 1];
                const auto& to = Values[next];
                // Rotations the short way round: q and -q are the same turn.
                auto dot = 0.f;
                for (size_t c = 0; c < value.size(); c++)
                {
                    dot += value[c] * to[c];
                }

                auto sign = Path == "rotation" && dot < 0.f ? -1.f : 1.f;
                for (size_t c = 0; c < value.size(); c++)
                {
                    value[c] += (to[c] * sign - value[c]) * share;
                }

                // Between two turns lies a shorter quaternion: it would shrink the node.
                auto length = std::sqrt(std::inner_product(value.begin(), value.end(), value.begin(), 0.f));
                for (auto& v : value)
                {
                    v = Path == "rotation" ? v / length : v;
                }

                return value;
            }
        };

        std::vector<Track> Tracks(const Json& animation) const
        {
            auto samplers = Array(&animation, "samplers");
            std::vector<Track> tracks;
            for (auto* channel : Array(&animation, "channels"))
            {
                auto* target = Get(channel, "target");
                auto path = Text(target, "path").value_or("");
                auto node = Int(target, "node");
                if (!node || (path != "translation" && path != "rotation" && path != "scale"))
                {
                    continue;
                }

                auto* sampler = ElementAt(samplers, Int(channel, "sampler").value_or(-1));
                auto interpolation = Text(sampler, "interpolation").value_or("LINEAR");
                if (interpolation != "LINEAR" && interpolation != "STEP")
                {
                    throw InvalidDataException(std::format("glTF animation of {}", interpolation.substr(0, Glb::MaxName)));
                }

                Track track{ElementAt(_nodes, *node), path, interpolation == "STEP", {}, {}};
                for (auto& t : Vectors(Int(sampler, "input").value_or(-1), 1))
                {
                    if (!std::isfinite(t[0]) || t[0] < 0.f || (!track.Times.empty() && t[0] <= track.Times.back()))
                    {
                        throw InvalidDataException("glTF animation times don't rise");
                    }

                    track.Times.push_back(t[0]);
                }

                track.Values = Vectors(Int(sampler, "output").value_or(-1), path == "rotation" ? 4 : 3);
                if (track.Times.empty() || track.Values.size() != track.Times.size())
                {
                    throw InvalidDataException("glTF animation of another value count");
                }

                tracks.push_back(std::move(track));
            }

            return tracks;
        }

        // The tracks' nodes at a time; what isn't animated stays the file's.
        Moved At(const std::vector<Track>& tracks, float time) const
        {
            std::unordered_map<const Json*, Own> nodes;
            for (const auto& t : tracks)
            {
                auto [node, added] = nodes.try_emplace(t.Node);
                auto& own = node->second;
                if (added)
                {
                    own = _owns.at(t.Node);
                    own.Matrix.clear();
                }

                auto& part = t.Path == "translation" ? own.Translation : t.Path == "rotation" ? own.Rotation : own.Scale;
                part = t.At(time);
            }

            Moved moved;
            for (const auto& [node, own] : nodes)
            {
                moved.emplace(node, own.Local());
            }

            return moved;
        }

        // An embedded image's bytes (external files aren't read).
        std::vector<byte> Image(const Json& image) const
        {
            auto view = Int(&image, "bufferView");
            if (!view)
            {
                throw InvalidDataException("glTF image not embedded");
            }

            auto type = Text(&image, "mimeType");
            if (type && *type != PngType)
            {
                throw InvalidDataException(std::format("glTF image of {}, not PNG", *type));
            }

            auto [offset, length, stride] = View(*view);
            return Bin::Slice(_bin, offset, length);
        }

        std::tuple<int, int, int> View(int index) const
        {
            auto* view = ElementAt(_bufferViews, index);
            if (Int(view, "buffer").value_or(0) != 0)
            {
                throw InvalidDataException("glTF data outside the GLB's buffer");
            }

            auto offset = Int(view, "byteOffset").value_or(0);
            auto length = Int(view, "byteLength").value_or(0);
            if (offset < 0 || length < 0 || static_cast<long long>(offset) + length > static_cast<long long>(_bin.size()))
            {
                throw InvalidDataException("glTF buffer view past the end");
            }

            return {offset, length, Int(view, "byteStride").value_or(0)};
        }

        // An accessor's elements of `components` numbers: floats, or
        // unsigned integers (normalized when the accessor says so).
        std::vector<std::vector<float>> Vectors(int index, int components) const
        {
            auto* accessor = ElementAt(_accessors, index);
            if (Get(accessor, "sparse") != nullptr)
            {
                throw InvalidDataException("glTF sparse accessors aren't read");
            }

            auto count = Int(accessor, "count").value_or(0);
            auto type = Int(accessor, "componentType").value_or(Float);
            auto* normalizedElement = Get(accessor, "normalized");
            auto normalized = normalizedElement != nullptr && normalizedElement->is_boolean() && normalizedElement->get<bool>();
            int size;
            switch (type)
            {
                case UnsignedByte: size = 1; break;
                case UnsignedShort: size = 2; break;
                case UnsignedInt:
                case Float: size = 4; break;
                default: throw InvalidDataException(std::format("glTF component type {}", type));
            }

            int offset = 0;
            int stride = 0;
            if (auto view = Int(accessor, "bufferView"))
            {
                int length;
                std::tie(offset, length, stride) = View(*view);
            }

            auto sum = static_cast<long long>(offset) + Int(accessor, "byteOffset").value_or(0);
            if (sum < std::numeric_limits<int>::min() || sum > std::numeric_limits<int>::max())
            {
                throw std::overflow_error("Arithmetic operation resulted in an overflow.");
            }

            offset = static_cast<int>(sum);
            stride = stride != 0 ? stride : size * components;
            if (count < 0 || offset < 0 || stride < 0
                || (count > 0 && offset + static_cast<long long>(count - 1) * stride + size * components > static_cast<long long>(_bin.size())))
            {
                throw InvalidDataException("glTF accessor past the end");
            }

            Spend(static_cast<size_t>(count));
            std::vector<std::vector<float>> result(count);
            for (auto i = 0; i < count; i++)
            {
                result[i].resize(components);
                for (auto c = 0; c < components; c++)
                {
                    auto at = offset + i * stride + c * size;
                    float value;
                    switch (type)
                    {
                        case Float:
                            value = Bin::F32(_bin, at);
                            break;
                        case UnsignedByte:
                            value = normalized ? _bin.at(at) / 255.0f : _bin.at(at);
                            break;
                        case UnsignedShort:
                            value = normalized ? Bin::U16(_bin, at) / 65535.0f : Bin::U16(_bin, at);
                            break;
                        default:
                            value = static_cast<float>(Bin::U32(_bin, at));
                            break;
                    }

                    result[i][c] = value;
                }
            }

            return result;
        }
    };

    Glb::Scene Glb::Read(std::span<const byte> bytes)
    {
        try
        {
            return Parse(bytes);
        }
        catch (const InvalidDataException&)
        {
            throw;
        }
        catch (const std::invalid_argument& e)
        {
            throw InvalidDataException(std::format("Broken glTF: {}", e.what()));
        }
        catch (const FormatException& e)
        {
            throw InvalidDataException(std::format("Broken glTF: {}", e.what()));
        }
        catch (const std::logic_error& e)
        {
            // InvalidOperationException, IndexOutOfRangeException (std::out_of_range).
            throw InvalidDataException(std::format("Broken glTF: {}", e.what()));
        }
        catch (const std::overflow_error& e)
        {
            throw InvalidDataException(std::format("Broken glTF: {}", e.what()));
        }
        catch (const nlohmann::json::exception& e)
        {
            throw InvalidDataException(std::format("Broken glTF: {}", e.what()));
        }
    }

    Glb::Scene Glb::Parse(std::span<const byte> bytes)
    {
        auto [jsonBytes, bin] = Chunks(bytes);
        Json root;
        try
        {
            root = Json::parse(jsonBytes.begin(), jsonBytes.end());
        }
        catch (const nlohmann::json::parse_error& e)
        {
            throw InvalidDataException(std::format("glTF JSON: {}", e.what()));
        }

        auto version = Text(Get(&root, "asset"), "version");
        if (!version || !Str::StartsWith(*version, "2."))
        {
            throw InvalidDataException("Not glTF 2.0");
        }

        Reader file(root, bin);
        std::vector<Glb::Material> materials;
        size_t pngBytes = 0;
        for (auto* material : Array(&root, "materials"))
        {
            materials.push_back(file.Material(*material));
            const auto& png = materials.back().Png;
            pngBytes += png ? png->size() : 0;
            if (pngBytes > MaxPngBytes)
            {
                throw InvalidDataException("glTF images too large together");
            }
        }

        std::vector<Mesh> meshes;
        size_t jointUses = 0;
        const auto listed = Array(&root, "meshes");
        const auto placed = file.Nodes();
        const std::unordered_map<const Json*, Matrix4x4> worlds(placed.begin(), placed.end());
        const auto motions = file.Motions();
        for (auto& [node, world] : placed)
        {
            auto index = Int(node, "mesh");
            if (!index)
            {
                continue;
            }

            if (meshes.size() == MaxMeshes)
            {
                throw InvalidDataException("glTF of too many meshes");
            }

            auto* mesh = ElementAt(listed, *index);
            auto name = Text(node, "name");
            if (!name)
            {
                name = Text(mesh, "name");
            }

            if (name && name->size() > MaxName)
            {
                throw InvalidDataException("glTF mesh name too long");
            }

            auto skin = Int(node, "skin");
            auto joints = skin ? file.Joints(*skin, worlds) : std::vector<Glb::Joint>{};
            jointUses += joints.size();
            if (jointUses > MaxJointUses)
            {
                throw InvalidDataException("glTF of too many joints");
            }

            std::vector<Glb::Primitive> primitives;
            for (auto* p : Array(mesh, "primitives"))
            {
                primitives.push_back(file.Primitive(*p, skin ? Matrix4x4::Identity() : world));
                if (skin)
                {
                    auto& made = primitives.back();
                    made.Skin = file.Skin(*p, made.Positions.size(), static_cast<int>(joints.size()));
                }
            }

            std::vector<Clip> clips;
            for (const auto& motion : skin ? std::span(motions) : std::span<const Reader::Motion>{})
            {
                Clip clip{motion.Name, {}};
                for (const auto& frame : motion.Frames)
                {
                    std::vector<Matrix4x4> pose;
                    for (auto& joint : file.Joints(*skin, frame))
                    {
                        pose.push_back(joint.ToPose);
                    }

                    clip.Poses.push_back(std::move(pose));
                }

                clips.push_back(std::move(clip));
            }

            meshes.push_back(Mesh{name.value_or(std::format("mesh{}", *index)), std::move(primitives), std::move(joints), std::move(clips)});
        }

        return Scene{std::move(meshes), std::move(materials)};
    }

    std::pair<std::vector<byte>, std::vector<byte>> Glb::Chunks(std::span<const byte> bytes)
    {
        if (bytes.size() < HeaderSize || Bin::U32(bytes, 0) != Magic)
        {
            throw InvalidDataException("Not a glTF binary file");
        }

        if (Bin::U32(bytes, 4) != Version)
        {
            throw InvalidDataException("Not glTF 2.0");
        }

        std::optional<std::vector<byte>> json;
        std::vector<byte> bin;
        auto total = static_cast<int>(bytes.size());
        auto at = HeaderSize;
        while (at + ChunkHeader <= total)
        {
            auto length = static_cast<int>(Bin::U32(bytes, at));
            auto type = Bin::U32(bytes, at + 4);
            if (length < 0 || length > total - at - ChunkHeader)
            {
                throw InvalidDataException("glTF chunk past the end");
            }

            auto data = Bin::Slice(bytes, at + ChunkHeader, length);
            if (type == JsonChunk)
            {
                json = std::move(data);
            }
            else if (type == BinChunk)
            {
                bin = std::move(data);
            }

            at += ChunkHeader + length;
        }

        if (!json)
        {
            throw InvalidDataException("glTF without JSON");
        }

        return {std::move(*json), std::move(bin)};
    }

    std::vector<byte> Glb::Write(const Scene& scene)
    {
        struct View
        {
            int Offset;
            int Length;
            std::optional<int> Target;
        };

        std::vector<byte> bin;
        std::vector<View> views;
        auto accessors = OrderedJson::array();

        auto addView = [&](std::span<const byte> data, std::optional<int> target)
        {
            while (bin.size() % Alignment != 0)
            {
                bin.push_back(0);
            }

            views.push_back(View{static_cast<int>(bin.size()), static_cast<int>(data.size()), target});
            bin.insert(bin.end(), data.begin(), data.end());
            return static_cast<int>(views.size()) - 1;
        };

        auto vector = [](Vector3 v) { return OrderedJson::array({JsonFloat(v.X), JsonFloat(v.Y), JsonFloat(v.Z)}); };

        auto addAccessor = [&](std::span<const byte> data, int count, int componentType, const char* type, std::optional<int> target,
                               std::optional<Vector3> min = std::nullopt, std::optional<Vector3> max = std::nullopt)
        {
            auto view = addView(data, target);
            OrderedJson accessor;
            accessor["bufferView"] = view;
            accessor["componentType"] = componentType;
            accessor["count"] = count;
            accessor["type"] = type;
            if (min && max)
            {
                accessor["min"] = vector(*min);
                accessor["max"] = vector(*max);
            }

            accessors.push_back(std::move(accessor));
            return static_cast<int>(accessors.size()) - 1;
        };

        OrderedJson root;
        root["asset"] = {{"version", "2.0"}, {"generator", "mdk-sdl"}};
        root["scene"] = 0;
        auto sceneNodes = OrderedJson::array();
        for (size_t i = 0; i < scene.Meshes.size(); i++)
        {
            sceneNodes.push_back(static_cast<int>(i));
        }

        OrderedJson sceneObject;
        sceneObject["nodes"] = std::move(sceneNodes);
        root["scenes"] = OrderedJson::array({std::move(sceneObject)});

        auto nodes = OrderedJson::array();
        for (size_t i = 0; i < scene.Meshes.size(); i++)
        {
            OrderedJson node;
            node["name"] = scene.Meshes[i].Name;
            node["mesh"] = static_cast<int>(i);
            nodes.push_back(std::move(node));
        }

        root["nodes"] = std::move(nodes);

        auto meshes = OrderedJson::array();
        for (auto& mesh : scene.Meshes)
        {
            OrderedJson meshObject;
            meshObject["name"] = mesh.Name;
            auto primitives = OrderedJson::array();
            for (auto& p : mesh.Primitives)
            {
                auto min = Vector3::Zero();
                auto max = Vector3::Zero();
                if (!p.Positions.empty())
                {
                    min = max = p.Positions[0];
                    for (size_t i = 1; i < p.Positions.size(); i++)
                    {
                        min = Vector3::Min(min, p.Positions[i]);
                        max = Vector3::Max(max, p.Positions[i]);
                    }
                }

                std::vector<byte> positionBytes;
                for (auto& v : p.Positions)
                {
                    Append(positionBytes, v.X);
                    Append(positionBytes, v.Y);
                    Append(positionBytes, v.Z);
                }

                std::vector<byte> uvBytes;
                for (auto& v : p.Uvs)
                {
                    Append(uvBytes, v.X);
                    Append(uvBytes, v.Y);
                }

                std::vector<byte> indexBytes;
                for (auto i : p.Indices)
                {
                    Append(indexBytes, static_cast<uint>(i));
                }

                auto position = addAccessor(positionBytes, static_cast<int>(p.Positions.size()), Float, "VEC3", ArrayBuffer, min, max);
                auto uv = addAccessor(uvBytes, static_cast<int>(p.Uvs.size()), Float, "VEC2", ArrayBuffer);
                auto indices = addAccessor(indexBytes, static_cast<int>(p.Indices.size()), UnsignedInt, "SCALAR", ElementArrayBuffer);
                OrderedJson primitive;
                primitive["attributes"] = {{"POSITION", position}, {"TEXCOORD_0", uv}};
                primitive["indices"] = indices;
                if (p.Material >= 0)
                {
                    primitive["material"] = p.Material;
                }

                primitive["mode"] = Triangles;
                primitives.push_back(std::move(primitive));
            }

            meshObject["primitives"] = std::move(primitives);
            meshes.push_back(std::move(meshObject));
        }

        root["meshes"] = std::move(meshes);

        std::vector<int> images;
        auto materials = OrderedJson::array();
        for (auto& material : scene.Materials)
        {
            OrderedJson materialObject;
            materialObject["name"] = material.Name;
            materialObject["doubleSided"] = true;
            OrderedJson pbr;
            pbr["baseColorFactor"] = OrderedJson::array({JsonFloat(material.Colour.X), JsonFloat(material.Colour.Y), JsonFloat(material.Colour.Z), JsonFloat(material.Colour.W)});
            if (material.Png)
            {
                pbr["baseColorTexture"] = {{"index", static_cast<int>(images.size())}};
                images.push_back(addView(*material.Png, std::nullopt));
            }

            pbr["metallicFactor"] = 0;
            pbr["roughnessFactor"] = 1;
            materialObject["pbrMetallicRoughness"] = std::move(pbr);
            materials.push_back(std::move(materialObject));
        }

        root["materials"] = std::move(materials);

        if (!images.empty())
        {
            auto textures = OrderedJson::array();
            for (size_t i = 0; i < images.size(); i++)
            {
                textures.push_back({{"source", static_cast<int>(i)}});
            }

            root["textures"] = std::move(textures);
            auto imageArray = OrderedJson::array();
            for (auto view : images)
            {
                OrderedJson image;
                image["bufferView"] = view;
                image["mimeType"] = PngType;
                imageArray.push_back(std::move(image));
            }

            root["images"] = std::move(imageArray);
        }

        root["accessors"] = std::move(accessors);

        while (bin.size() % Alignment != 0)
        {
            bin.push_back(0);
        }

        auto bufferViews = OrderedJson::array();
        for (auto& view : views)
        {
            OrderedJson viewObject;
            viewObject["buffer"] = 0;
            viewObject["byteOffset"] = view.Offset;
            viewObject["byteLength"] = view.Length;
            if (view.Target)
            {
                viewObject["target"] = *view.Target;
            }

            bufferViews.push_back(std::move(viewObject));
        }

        root["bufferViews"] = std::move(bufferViews);
        OrderedJson buffer;
        buffer["byteLength"] = static_cast<long long>(bin.size());
        root["buffers"] = OrderedJson::array({std::move(buffer)});

        auto text = root.dump();
        return Pack(std::vector<byte>(text.begin(), text.end()), bin);
    }

    std::vector<byte> Glb::Pack(const std::vector<byte>& json, const std::vector<byte>& bin)
    {
        auto jsonLength = Aligned(static_cast<int>(json.size()));
        auto binLength = static_cast<int>(bin.size());
        auto total = HeaderSize + ChunkHeader + jsonLength + (binLength > 0 ? ChunkHeader + binLength : 0);
        std::vector<byte> file(total);
        WriteUInt32(file, 0, Magic);
        WriteUInt32(file, 4, Version);
        WriteUInt32(file, 8, static_cast<uint>(total));
        WriteUInt32(file, HeaderSize, static_cast<uint>(jsonLength));
        WriteUInt32(file, HeaderSize + 4, JsonChunk);
        std::fill_n(file.begin() + HeaderSize + ChunkHeader, jsonLength, static_cast<byte>(' '));
        std::copy(json.begin(), json.end(), file.begin() + HeaderSize + ChunkHeader);
        if (binLength == 0)
        {
            return file;
        }

        auto at = HeaderSize + ChunkHeader + jsonLength;
        WriteUInt32(file, at, static_cast<uint>(binLength));
        WriteUInt32(file, at + 4, BinChunk);
        std::copy(bin.begin(), bin.end(), file.begin() + at + ChunkHeader);
        return file;
    }

    int Glb::Aligned(int length) { return (length + Alignment - 1) / Alignment * Alignment; }
}
