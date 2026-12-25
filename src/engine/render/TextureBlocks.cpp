#include "engine/render/TextureBlocks.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <exception>
#include <format>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>

#include <astcenc.h>
#include <libdeflate.h>
#include <retroeng/core/block_image.h>
#include <retroeng/core/ktx2.h>
#include <retroeng/render/colour_mips.h>

#include "core/IoErrors.h"
#include "core/Parallel.h"
#include "engine/render/Bc7.h"

namespace Mdk::Engine::Render
{
    using retroeng::BlockFormat;
    using retroeng::BlockImage;

    namespace
    {
        constexpr int Channels = 4;
        constexpr int BlockSide = 4;
        constexpr int BlockBytes = 16;
        // Smaller images take next to nothing.
        constexpr int LeastSide = 64;
        // Larger ones take a phone's memory while they're compressed.
        constexpr int MostSide = 4096;
        constexpr size_t MostLayers = 2;
        // The blocks' rows a thread takes at a time; a level of one band is made by the caller alone.
        constexpr int BandRows = 32;

        constexpr std::array<byte, 8> Mark{'M', 'D', 'K', 'B', 'L', 'K', '0', '2'};

        BlockFormat FormatOf(BlockKind kind)
        {
            switch (kind)
            {
            case BlockKind::Bc7:
                return BlockFormat::Bc7;
            case BlockKind::Astc:
                return BlockFormat::Astc4x4;
            default:
                throw std::invalid_argument("no block kind");
            }
        }

        int Blocks(int side) { return (side + BlockSide - 1) / BlockSide; }

        // A side in whole blocks, the nearest: 258 ─► 260. The GPU takes no other for level 0; a surface
        // shows its whole texture, whatever its size.
        int Snapped(int side) { return (side + BlockSide / 2) / BlockSide * BlockSide; }

        // Catmull-Rom's weights of four texels for a point `t` of the way from the second to the third.
        std::array<float, 4> Weights(float t)
        {
            return {0.5f * t * (-1.f + t * (2.f - t)), 0.5f * (2.f + t * t * (3.f * t - 5.f)), 0.5f * t * (1.f + t * (4.f - 3.f * t)),
                0.5f * t * t * (t - 1.f)};
        }

        // An image `count` texels along one axis, resampled to `made`: steps between texels along the
        // axis, and across its `lines` lines.
        std::vector<byte> Resampled(const std::vector<byte>& from, int count, int made, int lines, size_t step, size_t line,
            size_t madeStep, size_t madeLine)
        {
            std::vector<byte> to(static_cast<size_t>(made) * lines * Channels);
            for (int i = 0; i < made; i++)
            {
                const auto at = (static_cast<float>(i) + 0.5f) * static_cast<float>(count) / static_cast<float>(made) - 0.5f;
                const auto first = static_cast<int>(MathF::Floor(at));
                const auto weights = Weights(at - static_cast<float>(first));
                for (int l = 0; l < lines; l++)
                {
                    for (int c = 0; c < Channels; c++)
                    {
                        auto sum = 0.5f;
                        for (int k = 0; k < static_cast<int>(weights.size()); k++)
                        {
                            const auto texel = Math::Clamp(first - 1 + k, 0, count - 1);
                            sum += weights[k] * static_cast<float>(from[(texel * step + l * line) * Channels + c]);
                        }

                        to[(i * madeStep + l * madeLine) * Channels + c] = static_cast<byte>(Math::Clamp(sum, 0.f, 255.f));
                    }
                }
            }

            return to;
        }

        // An image at another size.
        std::vector<byte> Resized(std::vector<byte> rgba, int width, int height, int across, int down)
        {
            if (across != width)
            {
                rgba = Resampled(rgba, width, across, height, 1, width, 1, across);
            }

            return down == height ? rgba : Resampled(rgba, height, down, across, across, 1, across, 1);
        }

        // A level at whole blocks, its last texels repeated: 2 x 1 ─► 4 x 4.
        std::vector<byte> Padded(std::vector<byte> texels, int width, int height)
        {
            const auto across = Blocks(width) * BlockSide;
            const auto down = Blocks(height) * BlockSide;
            if (across == width && down == height)
            {
                return texels;
            }

            std::vector<byte> padded(static_cast<size_t>(across) * down * Channels);
            for (int y = 0; y < down; y++)
            {
                for (int x = 0; x < across; x++)
                {
                    const auto from = static_cast<size_t>(Math::Min(y, height - 1)) * width + Math::Min(x, width - 1);
                    const auto to = static_cast<size_t>(y) * across + x;
                    std::memcpy(&padded[to * Channels], &texels[from * Channels], Channels);
                }
            }

            return padded;
        }

        // An image of whole blocks as BC7.
        std::vector<byte> ToBc7(const std::vector<byte>& texels, int width, int height)
        {
            const auto rows = height / BlockSide;
            const auto rowTexels = static_cast<size_t>(width) * BlockSide * Channels;
            const auto rowBytes = static_cast<size_t>(width) / BlockSide * BlockBytes;
            std::vector<byte> blocks(rowBytes * rows);
            Parallel::For(0, (rows + BandRows - 1) / BandRows, [&](int band)
            {
                const auto first = band * BandRows;
                const auto made = Bc7::encode(&texels[rowTexels * first], width, Math::Min(BandRows, rows - first) * BlockSide);
                std::copy(made.begin(), made.end(), blocks.begin() + static_cast<std::ptrdiff_t>(rowBytes * first));
            });
            return blocks;
        }

        // The ASTC encoder: its tables take a while to make, so they're kept for the next image.
        class AstcEncoder
        {
        public:
            static AstcEncoder& Shared()
            {
                static AstcEncoder encoder;
                return encoder;
            }

            // An image of whole blocks as ASTC 4 x 4.
            std::vector<byte> Encode(std::vector<byte>& texels, int width, int height)
            {
                const std::lock_guard lock(_lock);
                std::vector<byte> blocks(static_cast<size_t>(width) / BlockSide * (height / BlockSide) * BlockBytes);
                void* slice = texels.data();
                astcenc_image image{static_cast<unsigned>(width), static_cast<unsigned>(height), 1, ASTCENC_TYPE_U8, &slice};
                const astcenc_swizzle asIs{ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A};

                // The encoder shares the work out among those who come: a small image needs one.
                const auto threads = height / BlockSide > BandRows ? _threads : 1;
                std::vector<astcenc_error> results(threads, ASTCENC_SUCCESS);
                Parallel::For(0, threads, [&](int i)
                {
                    results[i] = astcenc_compress_image(_context, &image, &asIs, blocks.data(), blocks.size(), static_cast<unsigned>(i));
                });
                astcenc_compress_reset(_context);
                for (const auto result : results)
                {
                    Check(result);
                }

                return blocks;
            }

        private:
            std::mutex _lock;
            int _threads = static_cast<int>(std::max(1u, std::thread::hardware_concurrency()));
            astcenc_context* _context = nullptr;

            AstcEncoder()
            {
                astcenc_config config{};
                Check(astcenc_config_init(ASTCENC_PRF_LDR_SRGB, BlockSide, BlockSide, 1, ASTCENC_PRE_FASTEST, 0, &config));
                Check(astcenc_context_alloc(&config, static_cast<unsigned>(_threads), &_context));
            }

            ~AstcEncoder() { astcenc_context_free(_context); }

            static void Check(astcenc_error error)
            {
                if (error != ASTCENC_SUCCESS)
                {
                    throw std::runtime_error(std::format("ASTC: {}", astcenc_get_error_string(error)));
                }
            }
        };

        BlockImage LayerOf(BlockKind kind, const std::vector<byte>& rgba, int width, int height)
        {
            const auto chain = retroeng::render::colour_mips::chain(rgba, width, height);
            std::vector<std::vector<byte>> levels;
            for (size_t level = 0; level < chain.size(); level++)
            {
                const auto w = Math::Max(width >> level, 1);
                const auto h = Math::Max(height >> level, 1);
                auto texels = Padded(chain[level], w, h);
                const auto across = Blocks(w) * BlockSide;
                const auto down = Blocks(h) * BlockSide;
                levels.push_back(kind == BlockKind::Bc7 ? ToBc7(texels, across, down) : AstcEncoder::Shared().Encode(texels, across, down));
            }

            return BlockImage(FormatOf(kind), width, height, std::move(levels));
        }

        uint32_t Checksum(std::span<const byte> bytes) { return libdeflate_crc32(0, bytes.data(), bytes.size()); }

        // A number's bytes, little endian.
        template <typename T>
        std::array<byte, sizeof(T)> BytesOf(T number)
        {
            std::array<byte, sizeof(T)> bytes{};
            for (size_t i = 0; i < sizeof(T); i++)
            {
                bytes[i] = static_cast<byte>(number >> (i * 8));
            }

            return bytes;
        }

        // Takes `size` bytes off the front of a file.
        std::span<const byte> Take(std::span<const byte>& file, ulong size)
        {
            if (size > file.size())
            {
                throw InvalidDataException("Texture blocks cut short");
            }

            const auto taken = file.first(static_cast<size_t>(size));
            file = file.subspan(static_cast<size_t>(size));
            return taken;
        }

        template <typename T>
        T TakeNumber(std::span<const byte>& file)
        {
            T number = 0;
            const auto bytes = Take(file, sizeof(T));
            for (size_t i = 0; i < sizeof(T); i++)
            {
                number |= static_cast<T>(bytes[i]) << (i * 8);
            }

            return number;
        }
    }

    TextureBlocks::TextureBlocks(std::vector<BlockImage> layers) : _layers(std::move(layers)) {}

    TextureBlocks::~TextureBlocks() = default;

    bool TextureBlocks::Fits(int width, int height)
    {
        return Math::Min(width, height) >= LeastSide && Math::Max(width, height) <= MostSide;
    }

    std::shared_ptr<const TextureBlocks> TextureBlocks::Compress(BlockKind kind, int width, int height, std::span<const byte> rgba,
        std::span<const byte> relief)
    {
        // The engine blends in linear light, a mod's edges are premultiplied in sRGB.
        std::vector<byte> colour(rgba.begin(), rgba.end());
        retroeng::render::colour_mips::premultiply_linear(colour.data(), colour.size());

        const auto across = Snapped(width);
        const auto down = Snapped(height);
        const auto layerOf = [&](std::vector<byte> texels) { return LayerOf(kind, Resized(std::move(texels), width, height, across, down), across, down); };
        std::vector<BlockImage> layers;
        layers.push_back(layerOf(std::move(colour)));
        if (!relief.empty())
        {
            layers.push_back(layerOf(std::vector<byte>(relief.begin(), relief.end())));
        }

        return std::shared_ptr<const TextureBlocks>(new TextureBlocks(std::move(layers)));
    }

    // The file, its numbers little endian:
    //   mark (8) | checksum of the rest (4) | per layer: size (8), a KTX 2.0 image
    std::vector<byte> TextureBlocks::Bytes() const
    {
        std::vector<byte> file(Mark.begin(), Mark.end());
        const auto start = file.size() + sizeof(uint32_t);
        file.resize(start);
        for (const auto& layer : _layers)
        {
            const auto image = retroeng::ktx2::write(layer);
            const auto size = BytesOf(static_cast<ulong>(image.size()));
            file.insert(file.end(), size.begin(), size.end());
            file.insert(file.end(), image.begin(), image.end());
        }

        std::ranges::copy(BytesOf(Checksum(std::span(file).subspan(start))), file.begin() + Mark.size());

        return file;
    }

    std::shared_ptr<const TextureBlocks> TextureBlocks::Parse(BlockKind kind, std::span<const byte> file)
    {
        if (!std::ranges::equal(Take(file, Mark.size()), Mark))
        {
            throw InvalidDataException("Not texture blocks");
        }

        if (TakeNumber<uint32_t>(file) != Checksum(file))
        {
            throw InvalidDataException("Texture blocks damaged");
        }

        std::vector<BlockImage> layers;
        while (!file.empty() && layers.size() < MostLayers)
        {
            const auto image = Take(file, TakeNumber<ulong>(file));
            try
            {
                layers.push_back(retroeng::ktx2::read(image.data(), image.size()));
            }
            catch (const std::runtime_error& e)
            {
                throw InvalidDataException(e.what());
            }
        }

        // What the renderer takes: this kind, all layers alike.
        const auto alike = [&](const BlockImage& layer)
        {
            return layer.format() == FormatOf(kind) && layer.width() == layers[0].width() && layer.height() == layers[0].height()
                && layer.levels().size() == layers[0].levels().size();
        };
        if (!file.empty() || layers.empty() || !std::ranges::all_of(layers, alike) || !Fits(layers[0].width(), layers[0].height())
            || Snapped(layers[0].width()) != layers[0].width() || Snapped(layers[0].height()) != layers[0].height())
        {
            throw InvalidDataException("Texture blocks of another kind");
        }

        return std::shared_ptr<const TextureBlocks>(new TextureBlocks(std::move(layers)));
    }

    size_t TextureBlocks::Size() const
    {
        size_t size = 0;
        for (const auto& layer : _layers)
        {
            for (const auto& level : layer.levels())
            {
                size += level.size();
            }
        }

        return size;
    }

    int TextureBlocks::Width() const { return _layers[0].width(); }
    int TextureBlocks::Height() const { return _layers[0].height(); }
}
