#include "engine/render/Renderer.h"

#include "core/Embedded.h"
#include "engine/platform/Window.h"

#include <retroeng/render/renderer.h>
#include <retroeng/render/shader_library.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_stdinc.h>

#include <array>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>

namespace Mdk::Engine::Render
{
    // The renderer's seam over RetroEng: the game's calls, ids and materials as the engine's.
    //   game ──► Renderer (ids, passes, panorama) ──► RetroEng (handles, render states, shaders)
    // The original look only: Lighting, the HD textures and stereo aren't passed on yet.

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

        // The panorama's texture and its palette.
        constexpr uint PanoramaTextures = 2;

        // Half the sky box's side: large, so the camera's position (its rounding) doesn't move
        // the sky; its corners stay before the nearest far plane (the fall's 8000).
        constexpr float SkyBoxHalf = 4000.0f;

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

        Retro::View ToView(const View& view)
        {
            return {ToMat(view.ViewProjection), ToMat(view.ClipToDirection), ToVec(view.Position)};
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

        // Texture 0, what an id never set names: one empty pixel.
        CreateRgbaTexture(1, 1, std::array<byte, sizeof(uint)>{});

        _farShader = shaders.register_shader(Retro::ShaderDesc::standard("mdk_far", 0, false), &Shaders);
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
            auto mirror = PanoramaMaterial(*Panorama, Panorama->MirrorSky, _mirrorShader, material.RowShift);
            mirror.depth_layer = material.DepthLayer;
            mirror.state = BandOf(mirror.state, Band);
            return mirror;
        }

        // Flat colours have no palette either.
        const auto palette = material.Texture == Material::None ? Material::None : material.Palette;
        return {TextureOf(material.Texture), TextureOf(palette), ToVec(material.Colour), material.FrameCount,
            BandOf(StateOf(material.Pass, material.Blend), Band), Retro::Shading::Original, material.DepthLayer};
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
        _engine->draw(MeshOf(mesh), firstVertex, vertexCount, Translate(material), frame, ToMat(world));
    }

    void Renderer::DrawLines(int mesh, int firstVertex, int vertexCount, const Material& material)
    {
        _hasBack |= Band == DepthBand::Back;
        _engine->draw_lines(MeshOf(mesh), firstVertex, vertexCount, Translate(material));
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
        auto material = PanoramaMaterial(*Panorama, Panorama->Sky, _skyShader, 0.0f);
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
        material.state = {FarQueue, Retro::Cull::None, Retro::Blend::Alpha, Retro::Depth::Write, Retro::Winding::Default, true};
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
    }

    void Renderer::Present(const View& view, Vector4 clearColour, const std::optional<std::string>& screenshot)
    {
        if (Overlay)
        {
            Overlay();
        }

        EndInset();
        ApplySettings();
        QueueSky();
        QueueFar();
        _engine->present(ToView(view), ToVec(clearColour), screenshot);
        Band = DepthBand::Front;
        _hasBack = false;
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

    // ---- The enhanced look: not passed on yet ----

    void Renderer::SetQuality(EffectQuality value) { _quality = value; }

    void Renderer::Prepare(const Material&) {}

    void Renderer::Replace(const Material&, int, int, std::vector<byte>) {}

    void Renderer::ReplaceImage(int, int, int, int, std::vector<byte>) {}

    long long Renderer::ColourBytes() const { return 0; }
}
