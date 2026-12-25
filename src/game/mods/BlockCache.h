#pragma once

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "core/DotNet.h"
#include "engine/render/TextureBlocks.h"
#include "game/hd_textures/HdImage.h"

namespace Mdk::Game::Mods
{
    // The mods' textures compressed for this GPU, kept in the user's folder: the first load of a level
    // compresses them, later ones read them, with no PNG to unpack. A file is named by what it was
    // made from, so a changed mod makes new ones and any mod may share them.
    //   PNG ─► SHA-256 ─► cache/textures/HASH-bc7.blocks ── is there ──► read
    //                                                    `─ else ─► decode ─► compress ─► write
    class BlockCache
    {
    public:
        using Decode = std::function<std::optional<HdTextures::HdImage>()>;
        // An image's relief (ReliefMap), or empty.
        using Relief = std::function<std::vector<byte>(const HdTextures::HdImage&)>;

        // All levels of the hi-res pack take about 0.7 GB.
        static constexpr long long Budget = 2LL << 30;

        // compressing: told how many were compressed so far, before each (the loading screen).
        // budget: bytes the folder may take.
        BlockCache(std::string folder, Engine::Render::BlockKind kind, std::function<void(int)> compressing = {},
            long long budget = Budget);

        static std::string FolderIn(const std::string& userFolder);

        // Bytes of the kept files.
        static long long Size(const std::string& folder);

        // Deletes the kept files.
        static void Clear(const std::string& folder);

        // Deletes the longest unused files until the rest fit in budget.
        static void Prune(const std::string& folder, long long budget);

        // A PNG's image in blocks; as decoded when it can't be compressed, null when it's broken.
        // variant: what else it's made of (the relief's scale), "" for nothing.
        std::optional<HdTextures::HdImage> Get(std::span<const byte> png, const std::string& variant, const Decode& decode,
            const Relief& relief = {});

        // The level is loaded: nobody to tell any more, and the folder is kept to its size.
        void Finish();

    private:
        static constexpr const char* Extension = ".blocks";
        static constexpr const char* PartExtension = ".part";

        std::string _folder;
        Engine::Render::BlockKind _kind;
        std::function<void(int)> _compressing;
        long long _budget;
        int _compressed = 0;
        // The folder's bytes, once known, and those this cache wrote: a mod of many images may not fill the disk.
        std::optional<long long> _size;
        long long _written = 0;
        // No room or no right to write: said once.
        bool _failed = false;
        // The images still held by a model, by name: the same one twice in a level is read once.
        std::map<std::string, std::weak_ptr<const Engine::Render::TextureBlocks>> _held;

        std::shared_ptr<const Engine::Render::TextureBlocks> Read(const std::string& name);

        void Write(const std::string& name, const Engine::Render::TextureBlocks& blocks);

        // Makes room in the budget for a new file; false: this level's own files fill it.
        bool MakeRoom(long long bytes);
    };
}
