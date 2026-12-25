#pragma once

#include <memory>
#include <span>
#include <vector>

#include "core/DotNet.h"

namespace retroeng
{
    class BlockImage;
}

namespace Mdk::Engine::Render
{
    // The compressed texels a GPU reads as they are: BC7 on desktops, ASTC 4 x 4 on phones; both a
    // quarter of RGBA8. None: the GPU has neither.
    enum class BlockKind { None, Bc7, Astc };

    // An image (and its relief) compressed for the GPU, with every mipmap. Made once, kept in a file.
    //   RGBA8 ─► mipmaps ─► 4 x 4 blocks of 16 bytes ─► Bytes() ─► file ─► Parse ─► Renderer::ReplaceBlocks
    class TextureBlocks
    {
    public:
        // The largest file there can be: two layers of 4096 x 4096 with their mips, and their headers.
        static constexpr long long MostBytes = 48LL << 20;

        // Whether an image of this size is worth it and can be: not tiny, not huge.
        static bool Fits(int width, int height);

        // Compresses a premultiplied RGBA8 image, its sides made whole blocks (Width, Height); relief: its
        // normals (ReliefMap), as large, or empty.
        static std::shared_ptr<const TextureBlocks> Compress(BlockKind kind, int width, int height, std::span<const byte> rgba,
            std::span<const byte> relief = {});

        // A file's; InvalidDataException when it's broken or of another kind.
        static std::shared_ptr<const TextureBlocks> Parse(BlockKind kind, std::span<const byte> file);

        std::vector<byte> Bytes() const;

        // The memory it takes, here and on the GPU.
        size_t Size() const;

        int Width() const;
        int Height() const;

        // The image, then its relief if any.
        const std::vector<retroeng::BlockImage>& Layers() const { return _layers; }

        ~TextureBlocks();

    private:
        std::vector<retroeng::BlockImage> _layers;

        explicit TextureBlocks(std::vector<retroeng::BlockImage> layers);
    };
}
