#include "engine/render/Renderer.h"

#include "core/Console.h"
#include "core/DotNet.h"
#include "core/Embedded.h"
#include "engine/platform/Window.h"
#include "engine/render/RetroDebug.h"

#include <retroeng/core/block_image.h>
#include <retroeng/core/file_io.h>
#include <retroeng/render/renderer.h>
#include <retroeng/render/shader_library.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_stdinc.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <format>
#include <stdexcept>
#include <string>

namespace Mdk::Engine::Render
{
    // The renderer's seam over RetroEng: the game's calls, ids and materials as the engine's.
    //   game ──► Renderer (ids, passes, panorama) ──► RetroEng (handles, render states, shaders)
    // Looks: Lighting unset is the original, set the enhanced one; two eyes are the engine's stereo.

    namespace Retro = retroeng::render;

    namespace
    {
        // The engine keeps the call order in queues below its opaque one: the original has no
        // depth buffer, so of two surfaces in one plane the later drawn shows.
        //   sky ─► solid ─► double-sided ─► mirrors ─► glass ─► on top ─► canvas
        enum Queue : int { SolidQueue = -900, DoubleSidedQueue, MirrorQueue, BlendedQueue, OnTopQueue };

        // The back band has the same queues earlier; then its depth is forgotten, so whatever the
        // front band draws covers it:
        //   sky ─► back: solid ... glass ─► far depth ─► front: solid ... glass ─► on top
        constexpr int BackQueues = -50;
        constexpr int FarQueue = SolidQueue - 1;

        // The enhanced look's queues. Only those from the engine's opaque one on cast shadows and
        // are in the depth the ambient occlusion reads. The engine sorts a queue's draws, so each
        // blended one gets a queue of its own to keep the call order:
        //   0 back: solid, double-sided, mirrors, glass, glass ... ─► far depth ─► 500 front: the same
        constexpr int LitBand = 500;
        constexpr int LitFarQueue = LitBand - 1;
        constexpr int MostBlended = 400;

        // A light's energy per unit of reach: fitted, the engine's falloff then meets the port's half way.
        constexpr float EnergyPerReach = 0.32f;

        // The glow's strength: the engine blurs light before the tone curve, brighter than the port's
        // own (0.8), and a lit red floor would tint the walls by it.
        constexpr float GlowIntensity = 0.25f;
        // Light above this shines: white after the tone curve is about 2 before it.
        constexpr float GlowThreshold = 1.5f;

        // Shadowed point lights a frame: the fires that matter most, and a slot kept for explosions.
        constexpr int LampShadows = 2;
        constexpr int FlashShadows = 1;
        // Seconds a fire's shadow fades in or out as fires change places.
        constexpr float ShadowFade = 0.25f;

        // Corners darken this far from their edge (units; Kurt is 5 tall), and how much.
        constexpr float OcclusionRadius = 12.0f;
        // The engine fades large particles out up to 60 units from the eye; Kurt fights at a tenth of that.
        constexpr float CloseFade = 0.1f;
        constexpr float OcclusionStrength = 1.5f;

        // Where parallel eyes (convergence 0) meet: far enough to be infinity.
        constexpr float ParallelDepth = 1e6f;

        // The panorama's texture and its palette.
        constexpr uint PanoramaTextures = 2;

        // Half the sky box's side: large, so the camera's position (its rounding) doesn't move
        // the sky; its corners stay before the nearest far plane (the fall's 8000).
        constexpr float SkyBoxHalf = 4000.0f;

        Retro::ViewFlags ToEngine(SceneView view)
        {
            // Only what's asked for: the engine draws Wireframe by itself as lines alone, and with
            // Normal as edges over the lit scene.
            auto flags = Retro::ViewFlags{};
            if (Has(view, SceneView::Normal))
            {
                flags = flags | Retro::ViewFlags::Normal;
            }

            if (Has(view, SceneView::Flat))
            {
                flags = flags | Retro::ViewFlags::Flat;
            }

            if (Has(view, SceneView::Wireframe))
            {
                flags = flags | Retro::ViewFlags::Wireframe;
            }

            if (Has(view, SceneView::Unlit))
            {
                flags = flags | Retro::ViewFlags::Unlit;
            }

            return flags;
        }

        Retro::RenderStyle ToEngine(SceneStyle style)
        {
            switch (style)
            {
            case SceneStyle::Ascii:
                return Retro::RenderStyle::Ascii;
            case SceneStyle::Engraving:
                return Retro::RenderStyle::Engraving;
            default:
                return Retro::RenderStyle::Default;
            }
        }

        Retro::AsciiColour ToEngine(GlyphColour colour)
        {
            switch (colour)
            {
            case GlyphColour::Green:
                return Retro::AsciiColour::Green;
            case GlyphColour::Amber:
                return Retro::AsciiColour::Amber;
            default:
                return Retro::AsciiColour::Source;
            }
        }

        // The game's shaders, embedded in the program.
        class GameShaders final : public Retro::ShaderSource
        {
        public:
            std::optional<std::vector<std::uint8_t>> read(std::string_view path) const override
            {
                const auto code = ::Mdk::Embedded::Find(path);
                if (code.empty())
                {
                    return std::nullopt;
                }

                return std::vector<std::uint8_t>(code.begin(), code.end());
            }
        };

        GameShaders Shaders;

        static_assert(sizeof(Vertex) == sizeof(Retro::Vertex));
        static_assert(offsetof(Vertex, Uv) == offsetof(Retro::Vertex, uv));
        static_assert(offsetof(Vertex, Colour) == offsetof(Retro::Vertex, colour));
        static_assert(offsetof(Vertex, Normal) == offsetof(Retro::Vertex, normal));

        const Retro::Vertex* Vertices(std::span<const Vertex> vertices)
        {
            return reinterpret_cast<const Retro::Vertex*>(vertices.data());
        }

        retroeng::Vec3 ToVec(Vector3 v) { return {v.X, v.Y, v.Z}; }
        retroeng::Vec4 ToVec(Vector4 v) { return {v.X, v.Y, v.Z, v.W}; }
        Retro::RectF ToRect(RectangleF r) { return {r.X, r.Y, r.Width, r.Height}; }

        // Both are System.Numerics': rows, a row vector times the matrix.
        retroeng::Mat4 ToMat(const Matrix4x4& matrix)
        {
            static_assert(sizeof(Matrix4x4) == sizeof(retroeng::Mat4));
            retroeng::Mat4 result;
            std::memcpy(&result, &matrix, sizeof(result));
            return result;
        }

        Retro::GpuBackend ToEngine(GpuBackend backend)
        {
            switch (backend)
            {
            case GpuBackend::Direct3D12:
                return Retro::GpuBackend::Direct3D12;
            case GpuBackend::Vulkan:
                return Retro::GpuBackend::Vulkan;
            case GpuBackend::Metal:
                return Retro::GpuBackend::Metal;
            default:
                return Retro::GpuBackend::Auto;
            }
        }

        GpuBackend FromEngine(Retro::GpuBackend backend)
        {
            switch (backend)
            {
            case Retro::GpuBackend::Direct3D12:
                return GpuBackend::Direct3D12;
            case Retro::GpuBackend::Vulkan:
                return GpuBackend::Vulkan;
            case Retro::GpuBackend::Metal:
                return GpuBackend::Metal;
            default:
                return GpuBackend::Auto;
            }
        }

        Retro::VSync ToEngine(VSync mode)
        {
            switch (mode)
            {
            case VSync::Off:
                return Retro::VSync::Off;
            case VSync::Adaptive:
                return Retro::VSync::Adaptive;
            default:
                return Retro::VSync::On;
            }
        }

        VSync FromEngine(Retro::VSync mode)
        {
            switch (mode)
            {
            case Retro::VSync::Off:
                return VSync::Off;
            case Retro::VSync::Adaptive:
                return VSync::Adaptive;
            default:
                return VSync::On;
            }
        }

        Retro::AntiAliasing ToEngine(AntiAliasing mode)
        {
            switch (mode)
            {
            case AntiAliasing::X2:
                return Retro::AntiAliasing::Msaa2;
            case AntiAliasing::X4:
                return Retro::AntiAliasing::Msaa4;
            default:
                return Retro::AntiAliasing::Off;
            }
        }

        Retro::Shading ToEngine(Shading shading)
        {
            switch (shading)
            {
            case Shading::Lit:
                return Retro::Shading::Lit;
            case Shading::Sprite:
                return Retro::Shading::Sprite;
            default:
                return Retro::Shading::Original;
            }
        }

        // A pass's queue, faces, blending and depth.
        Retro::RenderState StateOf(Pass pass, Blend blend)
        {
            const auto mixed = blend == Blend::Add ? Retro::Blend::Add : Retro::Blend::Alpha;
            switch (pass)
            {
            case Pass::Solid:
                return {SolidQueue, Retro::Cull::Back};
            case Pass::DoubleSided:
                return {DoubleSidedQueue, Retro::Cull::None};
            case Pass::Mirror:
                return {MirrorQueue, Retro::Cull::None};
            case Pass::Blended:
                return {BlendedQueue, Retro::Cull::None, mixed, Retro::Depth::Test};
            case Pass::OnTop:
                return {OnTopQueue, Retro::Cull::None, Retro::Blend::Opaque, Retro::Depth::Off};
            default:
                return {Retro::queues::overlay, Retro::Cull::None, mixed, Retro::Depth::Off};
            }
        }

        // SDL's Direct3D 12 backend keeps the vertex strides of the pipeline drawn before: after a
        // shader of ours every draw of an engine batch reads the first one's colour and place.
        // Draws go one by one there until SDL or the engine binds anew. Before the first frame:
        // the engine reads the switch once.
        void StopBatches()
        {
            if (!SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "RETROENG_NOSLOTS", "1", true))
            {
                throw std::runtime_error(std::string("SDL_SetEnvironmentVariable: ") + SDL_GetError());
            }
        }

        // The state in a depth band. What ignores depth shows over both bands.
        Retro::RenderState BandOf(Retro::RenderState state, DepthBand band)
        {
            if (band == DepthBand::Back && state.queue < OnTopQueue)
            {
                state.queue += BackQueues;
            }

            return state;
        }

        // The state's queue in the enhanced look, in a depth band; blended counts the frame's
        // blended draws.
        Retro::RenderState LitOf(Retro::RenderState state, DepthBand band, int& blended)
        {
            // Over both bands and all the blended draws.
            if (state.queue == OnTopQueue)
            {
                state.queue += LitBand - SolidQueue + MostBlended;
                return state;
            }

            const auto isBlended = state.queue == BlendedQueue;
            state.queue += (band == DepthBand::Front ? LitBand : 0) - SolidQueue;
            if (isBlended)
            {
                state.queue += Math::Min(blended++, MostBlended);
            }

            return state;
        }

        // Glass in the enhanced look. The original mixed sRGB, a c + (1 - a) d; the engine mixes linear
        // light, where no single alpha gives that: tints fade over a bright background or fog a dark
        // one. Two draws come close, channel by channel: what is behind multiplied, then light added.
        //   linear(a c + (1 - a) d) ≈ Added + Multiplied × linear(d), exact at d = 0 and Middle
        struct GlassLight
        {
            Retro::Vec4 Multiplied;
            Retro::Vec4 Added;
        };

        GlassLight LightOf(Vector4 colour)
        {
            constexpr float Gamma = 2.2f;
            constexpr float Middle = 0.75f;
            const auto cover = Math::Clamp(colour.W, 0.0f, 1.0f);
            const auto factor = [cover](float c)
            {
                const auto black = MathF::Pow(cover * c, Gamma);
                const auto middle = MathF::Pow(cover * c + (1.0f - cover) * Middle, Gamma);
                // sRGB, as the engine takes its colours.
                return MathF::Pow((middle - black) / MathF::Pow(Middle, Gamma), 1.0f / Gamma);
            };
            return {{factor(colour.X), factor(colour.Y), factor(colour.Z), 1.0f},
                {cover * colour.X, cover * colour.Y, cover * colour.Z, 1.0f}};
        }

        // The light as the engine takes it. The exposure goes into the light: the engine's own
        // would brighten the sky and the sprites too.
        Retro::Lighting ToEngine(const Lighting& lighting, const Effects& effects, EffectQuality quality)
        {
            // Under a roof only the point lights cast shadows.
            const auto sunCasts = lighting.Shadows == Shadows::On && effects.Shadows != ShadowLights::Off;
            const auto shadows = !sunCasts && effects.Shadows != ShadowLights::All ? Retro::ShadowQuality::Off
                : quality == EffectQuality::Full ? Retro::ShadowQuality::High : Retro::ShadowQuality::Low;
            const auto exposed = [&lighting](Vector3 light) { return ToVec(light * lighting.Exposure); };
            Retro::Lighting result(ToVec(lighting.SunDirection), exposed(lighting.Sun), exposed(lighting.Sky), exposed(lighting.Ground), shadows,
                lighting.ShadowDistance, lighting.Glow, ToVec(lighting.HazeColour), lighting.HazeDensity);
            result.glow_intensity = GlowIntensity;
            result.glow_threshold = GlowThreshold;
            result.sun_shadows = sunCasts ? Retro::Shadows::On : Retro::Shadows::Off;
            result.point_shadow_count = effects.Shadows == ShadowLights::All ? LampShadows + FlashShadows : 0;
            result.flash_shadow_slots = effects.Shadows == ShadowLights::All ? FlashShadows : 0;
            result.point_shadow_fade = ShadowFade;
            // Read for every pixel in a light's reach: the cheapest filter.
            result.point_shadow_filter = Retro::ShadowFilter::Single;
            result.surface_relief = effects.Relief == Effect::On;
            result.occlusion_radius = OcclusionRadius;
            result.occlusion_strength = effects.Occlusion == Effect::On ? OcclusionStrength : 0.0f;
            return result;
        }

        Matrix4x4 WorldToView(const View& view)
        {
            return Matrix4x4::CreateLookAt(view.Position, view.Position + view.Camera->Forward, view.Camera->Up);
        }

        // The camera as the point lights' grid sees it: its frustum, widened to hold an off-centre one.
        Retro::Lens LensOf(const View& view)
        {
            const auto& projection = view.Camera->Projection;
            const auto across = (1.0f + MathF::Abs(projection.M31)) / projection.M11;
            const auto upwards = (1.0f + MathF::Abs(projection.M32)) / projection.M22;
            // The far plane, from M33 = f / (n - f) and M43 = n f / (n - f).
            const auto farZ = projection.M43 / (projection.M33 + 1.0f);
            return {ToMat(WorldToView(view)), 2.0f * std::atan(upwards), across / upwards, view.Camera->Near, farZ};
        }

        Retro::View ToView(const View& view)
        {
            Retro::View result(ToMat(view.ViewProjection), ToMat(view.ClipToDirection), ToVec(view.Position));
            if (view.Camera.has_value())
            {
                result.lens = LensOf(view);
            }

            return result;
        }

        Retro::StereoOutput ToEngine(Stereo mode)
        {
            using Layout = Retro::StereoLayout;
            switch (mode)
            {
            case Stereo::Sbs:
                return Retro::StereoOutput{Layout::SideBySide};
            case Stereo::SbsFull:
                return Retro::StereoOutput{Layout::SideBySideFull};
            case Stereo::CrossView:
                return Retro::StereoOutput{Layout::SideBySideFull, true};
            case Stereo::Interlaced:
                return Retro::StereoOutput{Layout::Interlaced};
            case Stereo::InterlacedReversed:
                return Retro::StereoOutput{Layout::Interlaced, true};
            case Stereo::Tab:
                return Retro::StereoOutput{Layout::TopBottom};
            case Stereo::TabReversed:
                return Retro::StereoOutput{Layout::TopBottom, true};
            case Stereo::Vr:
                return Retro::StereoOutput{Layout::Viewer, false, Retro::LensProfile::generic()};
            default:
                return Retro::StereoOutput::mono();
            }
        }

        // Whether the engine takes an image of this size as a replacement (it throws at bigger ones):
        // its layers, each with every mip. A mod's image too big is left out, the game's own stays.
        bool Replaceable(int width, int height, int layers)
        {
            constexpr long long BytesPerTexel = 4;
            auto bytes = 0LL;
            for (auto w = width, h = height;; w = Math::Max(w / 2, 1), h = Math::Max(h / 2, 1))
            {
                bytes += BytesPerTexel * w * h * layers;
                if (w <= 1 && h <= 1)
                {
                    break;
                }
            }

            if (bytes <= Retro::Renderer::max_replaced_bytes)
            {
                return true;
            }

            Console::Error().WriteLine(std::format("Image {}x{}: too big for a texture, the game's own is kept", width, height));
            return false;
        }

        // A box around the origin, two triangles a face.
        std::vector<Retro::Vertex> BoxVertices(float half)
        {
            constexpr int Axes = 3;
            constexpr std::array<std::array<float, 2>, 6> Corners{{{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}}};
            std::vector<Retro::Vertex> vertices;
            for (int axis = 0; axis < Axes; axis++)
            {
                for (const float side : {-half, half})
                {
                    for (const auto& corner : Corners)
                    {
                        std::array<float, Axes> at{};
                        at[axis] = side;
                        at[(axis + 1) % Axes] = corner[0] * half;
                        at[(axis + 2) % Axes] = corner[1] * half;
                        vertices.emplace_back(retroeng::Vec3{at[0], at[1], at[2]}, retroeng::Vec2{});
                    }
                }
            }

            return vertices;
        }
    }

    Renderer::Renderer(Platform::Window& window, GpuBackend backend) : _window(window), _requested(backend)
    {
#if defined(NDEBUG)
        constexpr bool Validation = false;
#else
        constexpr bool Validation = true;
#endif
        _engine = std::make_unique<Retro::Renderer>(window.Engine(), ToEngine(backend), Validation);
        const auto& gpu = _engine->gpu();
        _gpu = GpuInfo{FromEngine(gpu.backend), gpu.device, gpu.driver_version};
        if (gpu.backend == Retro::GpuBackend::Direct3D12)
        {
            StopBatches();
        }

        _swapchainFormat = _engine->swapchain_format();
        _depthFormatName = _engine->depth_format();

        auto& shaders = _engine->shaders();
        _skyShader = shaders.register_shader(Retro::ShaderDesc::standard("mdk_sky", PanoramaTextures, false), &Shaders);
        _mirrorShader = shaders.register_shader(Retro::ShaderDesc::standard("mdk_mirror", PanoramaTextures, false), &Shaders);
        _skyImageShader = shaders.register_shader(Retro::ShaderDesc::standard("mdk_sky_image", PanoramaTextures, false), &Shaders);
        _mirrorImageShader = shaders.register_shader(Retro::ShaderDesc::standard("mdk_mirror_image", PanoramaTextures, false), &Shaders);

        // Texture 0, what an id never set names: one empty pixel.
        CreateRgbaTexture(1, 1, std::array<byte, sizeof(uint)>{});

        _farShader = shaders.register_shader(Retro::ShaderDesc::standard("mdk_far", 0, false), &Shaders);
        _imageShader = shaders.register_shader(Retro::ShaderDesc::standard("mdk_image", 1, false), &Shaders);
        const auto box = BoxVertices(SkyBoxHalf);
        _skyBox = _engine->create_mesh(box.data(), box.size());
    }

    Renderer::~Renderer() = default;

    std::vector<GpuBackend> Renderer::Backends()
    {
        std::vector<GpuBackend> backends;
        for (const auto backend : Retro::Renderer::backends())
        {
            backends.push_back(FromEngine(backend));
        }

        return backends;
    }

    // ---- Resources: the engine's handles, by the game's ids ----

    int Renderer::AddTexture(Retro::TextureHandle texture)
    {
        _textures.push_back(texture);
        return static_cast<int>(_textures.size()) - 1;
    }

    int Renderer::AddMesh(Retro::MeshHandle mesh)
    {
        _buffers.push_back(mesh);
        return static_cast<int>(_buffers.size()) - 1;
    }

    Retro::TextureHandle Renderer::TextureOf(int texture) const
    {
        return texture == Material::None ? Retro::TextureHandle::none() : _textures[texture];
    }

    int Renderer::CreateIndexTexture(int width, int height, std::span<const byte> indices)
    {
        return AddTexture(_engine->create_index_texture(width, height, indices.data(), indices.size()));
    }

    int Renderer::CreatePalette(std::span<const byte> rgba)
    {
        return AddTexture(_engine->create_palette(rgba.data(), rgba.size()));
    }

    int Renderer::CreateRgbaTexture(int width, int height, std::span<const byte> rgba)
    {
        return AddTexture(_engine->create_rgba_texture(width, height, rgba.data(), rgba.size()));
    }

    std::optional<int> Renderer::CreateImage(int width, int height, std::span<const byte> rgba)
    {
        if (!Replaceable(width, height, 1))
        {
            return std::nullopt;
        }

        return AddTexture(_engine->create_rgba_texture(width, height, rgba.data(), rgba.size(), true, Retro::TextureMips::Built));
    }

    void Renderer::UpdateTexture(int texture, int width, int height, std::span<const byte> pixels)
    {
        _engine->update_texture(_textures[texture], width, height, pixels.data(), pixels.size());
    }

    int Renderer::CreateMesh(std::span<const Vertex> vertices)
    {
        return AddMesh(_engine->create_mesh(Vertices(vertices), vertices.size()));
    }

    int Renderer::CreateDynamicMesh(int capacity) { return AddMesh(_engine->create_dynamic_mesh(capacity)); }

    void Renderer::UpdateMesh(int mesh, std::span<const Vertex> vertices)
    {
        _engine->update_mesh(_buffers[mesh], Vertices(vertices), vertices.size());
    }

    void Renderer::Release(Scope scope)
    {
        while (static_cast<int>(_textures.size()) > scope.Textures)
        {
            _engine->destroy(_textures.back());
            _textures.pop_back();
        }

        while (static_cast<int>(_buffers.size()) > scope.Buffers)
        {
            _engine->destroy(_buffers.back());
            _buffers.pop_back();
        }

        Panorama.reset();
        Backdrop = Render::Backdrop::Sky;
        Lighting.reset();
        _lights.Clear();
    }

    // ---- Materials ----

    Retro::Material Renderer::Translate(const Material& material) const
    {
        if (material.Pass == Pass::Mirror)
        {
            const auto image = Panorama->MirrorImage;
            auto mirror = PanoramaMaterial(*Panorama, image.value_or(Panorama->MirrorSky), image ? _mirrorImageShader : _mirrorShader, material.RowShift);
            mirror.sampling = image ? Retro::Sampling::Linear : Retro::Sampling::Nearest;
            mirror.depth_layer = material.DepthLayer;
            return mirror;
        }

        if (material.Shading == Shading::Image)
        {
            Retro::Material image(TextureOf(material.Texture), {}, ToVec(material.Colour), 1, StateOf(material.Pass, material.Blend));
            image.shader = _imageShader;
            image.parameters = ToVec(material.Added);
            image.sampling = Retro::Sampling::Linear;
            image.depth_layer = material.DepthLayer;
            return image;
        }

        // Flat colours have no palette either.
        const auto palette = material.Texture == Material::None ? Material::None : material.Palette;
        return {TextureOf(material.Texture), TextureOf(palette), ToVec(material.Colour), material.FrameCount,
            StateOf(material.Pass, material.Blend), ToEngine(material.Shading), material.DepthLayer};
    }

    Retro::Material Renderer::Placed(const Material& material)
    {
        auto placed = Translate(material);
        if (placed.state.canvas())
        {
            return placed;
        }

        if (!Lighting.has_value())
        {
            placed.state = BandOf(placed.state, Band);
            return placed;
        }

        placed.state = LitOf(placed.state, Band, _blended);
        return placed;
    }

    Retro::Material Renderer::PanoramaMaterial(const Render::Panorama& panorama, int texture, int shader, float rowShift) const
    {
        Retro::Material material(_textures[texture], _textures[panorama.Palette],
            {panorama.WrapWidth, panorama.HorizonRow, panorama.Offset, panorama.Height}, 1, StateOf(Pass::Mirror, Blend::Alpha));
        material.shader = shader;
        material.parameters = {static_cast<float>(panorama.TopColour), static_cast<float>(panorama.BottomColour), rowShift,
            static_cast<float>(panorama.Sampling)};
        return material;
    }

    // ---- Drawing ----

    std::span<Vertex> Renderer::Stream(int count, int& mesh, int& first)
    {
        Retro::MeshHandle stream;
        auto* vertices = _engine->stream(count, stream, first);
        mesh = StreamMesh;
        if (vertices == nullptr)
        {
            return {};
        }

        _streamHandle = stream;
        return {reinterpret_cast<Vertex*>(vertices), static_cast<size_t>(count)};
    }

    Retro::MeshHandle Renderer::MeshOf(int mesh) const { return mesh == StreamMesh ? _streamHandle : _buffers[mesh]; }

    void Renderer::Draw(int mesh, int firstVertex, int vertexCount, const Material& material, int frame)
    {
        Draw(mesh, firstVertex, vertexCount, material, frame, Matrix4x4::Identity());
    }

    void Renderer::Draw(int mesh, int firstVertex, int vertexCount, const Material& material, int frame, const Matrix4x4& world)
    {
        // Mirrors show nothing without a panorama.
        if (material.Pass == Pass::Mirror && !Panorama.has_value())
        {
            return;
        }

        _hasBack |= Band == DepthBand::Back;
        const auto isGlass = Lighting.has_value() && material.Pass == Pass::Blended && material.Blend == Blend::Alpha
            && material.Texture == Material::None;
        if (!isGlass)
        {
            _engine->draw(MeshOf(mesh), firstVertex, vertexCount, Placed(material), frame, ToMat(world));
            return;
        }

        const auto light = LightOf(material.Colour);
        auto glass = Placed(material);
        glass.colour = light.Multiplied;
        glass.state.blend = Retro::Blend::Multiply;
        _engine->draw(MeshOf(mesh), firstVertex, vertexCount, glass, frame, ToMat(world));

        glass = Placed(material);
        glass.colour = light.Added;
        glass.state.blend = Retro::Blend::Add;
        _engine->draw(MeshOf(mesh), firstVertex, vertexCount, glass, frame, ToMat(world));
    }

    void Renderer::DrawLines(int mesh, int firstVertex, int vertexCount, const Material& material)
    {
        _hasBack |= Band == DepthBand::Back;
        _engine->draw_lines(MeshOf(mesh), firstVertex, vertexCount, Placed(material));
    }

    void Renderer::Collect(std::span<const Glow> glows)
    {
        _particles.clear();
        for (const auto& glow : glows)
        {
            Retro::Particle particle{ToVec(glow.Position), glow.Size, ToVec(glow.Colour), glow.Spin, glow.Seed};
            particle.shape = glow.Axis == Vector3::Zero() ? Retro::ParticleShape::Disc : Retro::ParticleShape::Streak;
            particle.axis = ToVec(glow.Axis);
            if (glow.Flame > 0.f)
            {
                particle.shape = Retro::ParticleShape::Flame;
                particle.stretch = glow.Flame;
                particle.up = ToVec(Vector3::UnitZ());
            }

            _particles.push_back(particle);
        }
    }

    void Renderer::DrawGlows(std::span<const Glow> glows, Blend blend, float softness, NearFade fade)
    {
        if (glows.empty())
        {
            return;
        }

        Collect(glows);

        _engine->draw_particles(_particles.data(), _particles.size(), blend == Blend::Add ? Retro::ParticleBlend::Add : Retro::ParticleBlend::Alpha, softness,
            true, fade == NearFade::Close ? CloseFade : 1.f);
    }

    void Renderer::DrawHaze(std::span<const Glow> glows, float softness)
    {
        if (glows.empty() || Effects.Haze == Effect::Off)
        {
            return;
        }

        Collect(glows);
        _engine->draw_particles(_particles.data(), _particles.size(), Retro::ParticleBlend::Distort, softness, true, CloseFade);
    }

    void Renderer::DrawImage(int texture, int palette, Vector2 textureSize, RectangleF source, RectangleF target, Vector4 tint)
    {
        _engine->draw_image(TextureOf(texture), TextureOf(palette), {textureSize.X, textureSize.Y}, ToRect(source), ToRect(target), ToVec(tint));
    }

    void Renderer::FillRect(RectangleF target, Vector4 colour) { _engine->fill_rect(ToRect(target), ToVec(colour)); }

    void Renderer::AddRect(RectangleF target, Vector4 colour) { _engine->add_rect(ToRect(target), ToVec(colour)); }

    void Renderer::FrameRect(RectangleF target, float width, Vector4 colour)
    {
        _engine->frame_rect(ToRect(target), width, ToVec(colour));
    }

    void Renderer::BeginInset(const View& view, RectangleF area, InsetContent content, InsetLayer layer)
    {
        // Backdrop::Clear blackens the main view only: the sky goes under the scene, in an inset
        // of its own.
        if (content == InsetContent::Scene && Panorama.has_value() && Backdrop == Render::Backdrop::Clear)
        {
            BeginInset(view, area, InsetContent::Own, layer);
            DrawSky();
            EndInset();
        }

        _engine->begin_inset(ToView(view), ToRect(area),
            content == InsetContent::Scene ? Retro::InsetContent::Scene : Retro::InsetContent::Own,
            layer == InsetLayer::UnderCanvas ? Retro::InsetLayer::UnderCanvas : Retro::InsetLayer::OverCanvas);
    }

    void Renderer::EndInset() { _engine->end_inset(); }

    // ---- Presenting ----

    void Renderer::QueueSky()
    {
        // Backdrop::Keep too: the engine clears every frame, and where the last one would show
        // (LEVEL3's CHMO_2, entered from HMO_2) it showed the sky.
        if (!Panorama.has_value() || Backdrop == Render::Backdrop::Clear)
        {
            return;
        }

        DrawSky();
    }

    void Renderer::DrawSky()
    {
        const auto image = Panorama->SkyImage;
        auto material = PanoramaMaterial(*Panorama, image.value_or(Panorama->Sky), image ? _skyImageShader : _skyShader, 0.0f);
        material.sampling = image ? Retro::Sampling::Linear : Retro::Sampling::Nearest;
        material.state = Retro::RenderState::sky();
        _engine->draw(_skyBox, 0, SkyBoxVertices, material);
    }

    void Renderer::QueueFar()
    {
        if (!_hasBack)
        {
            return;
        }

        Retro::Material material;
        material.shader = _farShader;
        material.state = {Lighting.has_value() ? LitFarQueue : FarQueue, Retro::Cull::None, Retro::Blend::Alpha, Retro::Depth::Write, Retro::Winding::Default, true};
        _engine->draw(_skyBox, 0, SkyBoxVertices, material);
    }

    void Renderer::ApplySettings()
    {
        _engine->set_hidden_size({HiddenSize.Width, HiddenSize.Height});
        _engine->set_render_scale(RenderScale);
        _engine->set_anti_aliasing(ToEngine(AntiAliasing));
        _engine->set_gamma(Gamma);
        _engine->set_sync(Sync == GpuSync::Wait ? Retro::GpuSync::Wait : Retro::GpuSync::Async);
        _engine->set_canvas_sampling(CanvasSampling == Sampling::Linear ? Retro::Sampling::Linear : Retro::Sampling::Nearest);
        _engine->set_canvas_output(ToEngine(StereoMode));
        _engine->set_view(ToEngine(DebugView));
        _engine->set_style(ToEngine(Style));
        Retro::AsciiStyle ascii;
        ascii.colour = ToEngine(Glyphs);
        _engine->set_ascii(ascii);
        ApplyLight();
    }

    void Renderer::ApplyLight()
    {
        // The depth pass knows no bands: where the front band covers a nearer back one its depth
        // isn't the scene's, so the scene tests its own.
        _engine->set_depth_sharing(_hasBack ? Retro::DepthSharing::Off : Retro::DepthSharing::On);
        if (!Lighting.has_value())
        {
            _engine->set_lighting(std::nullopt);
            _engine->set_lights(nullptr, 0);
            return;
        }

        _engine->set_lighting(ToEngine(*Lighting, Effects, _quality));

        std::array<PointLight, PointLights::Gathered> nearest;
        std::array<Retro::PointLight, PointLights::Gathered> lights;
        const auto count = Effects.Lights == Effect::On ? _lights.Pack(_eye, nearest) : 0;
        for (int i = 0; i < count; i++)
        {
            const auto& light = nearest[i];
            lights[i] = {ToVec(light.Position), ToVec(light.Colour), light.Radius, light.Radius * EnergyPerReach * Lighting->Exposure};
            lights[i].casts_shadow = light.Shadow != LightShadow::None && Effects.Shadows == ShadowLights::All;
            lights[i].shadow_role = light.Shadow == LightShadow::Flash ? Retro::ShadowRole::Flash : Retro::ShadowRole::Lamp;
        }

        _engine->set_lights(lights.data(), static_cast<size_t>(count));
    }

    Retro::FrameViews Renderer::Views(const View& view) const
    {
        const auto output = ToEngine(StereoMode);
        if (!output.is_stereo())
        {
            return Retro::FrameViews::mono(ToView(view));
        }

        // A 2D screen has no camera: the same picture in both eyes.
        if (!view.Camera.has_value())
        {
            const Retro::EyeView eye(ToView(view), {});
            return {ToView(view), eye, eye, output};
        }

        // The command line's numbers aren't checked, and the rig throws at endless ones.
        const auto separation = std::isfinite(StereoSeparation) ? StereoSeparation : 0.0f;
        const auto meets = std::isfinite(StereoConvergence) && StereoConvergence > 0.0f;
        const Retro::StereoRig rig(separation, meets ? StereoConvergence : ParallelDepth);
        return rig.views(ToMat(WorldToView(view)), ToMat(view.Camera->Projection), ToVec(view.Position), output, LensOf(view));
    }

    // ---- The engine's debug tools ----

    void Renderer::ShowDebug(const DebugPanel& panel)
    {
        if (_debug == nullptr)
        {
            _debug = std::make_unique<RetroDebug>(*_engine);
        }

        const auto safe = CanvasSafeArea();
        _debug->Show(panel, {safe.Left() / CanvasHeight, std::max(panel.Top, safe.Top()) / CanvasHeight,
            (CanvasWidth() - safe.Right()) / CanvasHeight, (CanvasHeight - safe.Bottom()) / CanvasHeight});
    }

    RenderFigures Renderer::Figures() const
    {
        const auto stats = _engine->stats();
        const auto memory = _engine->memory();
        const auto group = [](const Retro::PassCounts& counts) { return RenderFigures::Group{counts.draw_calls, counts.triangles}; };
        return {group(stats.scene), group(stats.shadows), group(stats.canvas), group(stats.post), _engine->texture_count(),
            _engine->mesh_count(), _engine->upload_submits(), memory.texture_bytes, memory.mesh_bytes};
    }

    void Renderer::Present(const View& view, Vector4 clearColour, const std::optional<std::string>& screenshot)
    {
        if (Overlay)
        {
            Overlay();
        }

        EndInset();
        _eye = view.Position;
        if (_debug != nullptr)
        {
            _debug->Aim(StereoMode == Render::Stereo::Off ? std::optional(ToMat(view.ViewProjection)) : std::nullopt);
        }

        ApplySettings();
        QueueSky();
        QueueFar();
        try
        {
            _engine->present(Views(view), ToVec(clearColour), screenshot);
        }
        catch (const retroeng::IoError& e)
        {
            // Only the picture is lost (a full disk, a read-only folder): the game goes on.
            Console::Error().WriteLine(std::format("Screenshot: {}", e.what()));
        }

        Band = DepthBand::Front;
        _hasBack = false;
        _blended = 0;
        if (_debug != nullptr)
        {
            _debug->EndFrame();
        }

        if (!_engine->presented())
        {
            return;
        }

        const auto target = _engine->target();
        _targetWidth = static_cast<uint>(target.width);
        _targetHeight = static_cast<uint>(target.height);
        _samples = static_cast<uint>(_engine->samples());
        const auto stats = _engine->stats();
        _stats = RenderStats{stats.draw_calls, stats.triangles, stats.gpu_wait};
    }

    void Renderer::SetVSync(Render::VSync value)
    {
        _engine->set_vsync(ToEngine(value));
        _vsync = FromEngine(_engine->vsync());
    }

    // ---- The enhanced look ----

    void Renderer::SetQuality(EffectQuality value) { _quality = value; }

    void Renderer::Prepare(const Material& material) { _engine->prepare(Translate(material)); }

    void Renderer::Replace(const Material& material, int width, int height, std::vector<byte> rgba)
    {
        // The engine keeps a layer more than the material's frames.
        const auto translated = Translate(material);
        if (!Replaceable(width, height, Math::Max(translated.frame_count, 1) + 1))
        {
            return;
        }

        _engine->replace(translated, width, height, rgba.data(), rgba.size());
    }

    bool Renderer::TakesRelief(int width, int height) { return Replaceable(width, height, 2); }

    void Renderer::ReplaceRelief(int texture, int width, int height, std::span<const byte> rgba, std::span<const byte> relief)
    {
        if (!TakesRelief(width, height))
        {
            return;
        }

        // Drawn through one palette, asked for right away: no need of the pixels once they're uploaded.
        _engine->replace_texture(TextureOf(texture), width, height, rgba.data(), rgba.size(), relief.data(), relief.size(), Retro::HdPixels::Released);
    }

    BlockKind Renderer::Blocks() const
    {
        if (_engine->supports_blocks(retroeng::BlockFormat::Bc7))
        {
            return BlockKind::Bc7;
        }

        return _engine->supports_blocks(retroeng::BlockFormat::Astc4x4) ? BlockKind::Astc : BlockKind::None;
    }

    void Renderer::ReplaceBlocks(int texture, const TextureBlocks& blocks)
    {
        const auto& layers = blocks.Layers();
        const auto* relief = layers.size() > 1 ? &layers[1] : nullptr;
        _engine->replace_texture(TextureOf(texture), layers[0], relief, Retro::HdPixels::Released);
    }

    void Renderer::ReplaceImage(int texture, int palette, int width, int height, std::vector<byte> rgba)
    {
        if (!Replaceable(width, height, 1))
        {
            return;
        }

        _engine->replace_image(TextureOf(texture), TextureOf(palette), width, height, rgba.data(), rgba.size());
    }

    long long Renderer::ColourBytes() const { return _engine->colour_bytes(); }
}
