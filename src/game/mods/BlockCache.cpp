#include "game/mods/BlockCache.h"

#include <algorithm>
#include <format>
#include <new>
#include <random>
#include <stdexcept>

#include "core/Console.h"
#include "core/Files.h"
#include "core/IoErrors.h"
#include "core/Sha256.h"

namespace Mdk::Game::Mods
{
    using Engine::Render::BlockKind;
    using Engine::Render::TextureBlocks;
    using HdTextures::HdImage;

    namespace
    {
        // A changed encoder or relief gets a new number: the old files are made again.
        constexpr const char* Version = "2";

        struct KeptFile
        {
            std::string Path;
            long long Size = 0;
            long long Used = 0;
        };

        std::vector<KeptFile> Kept(const std::string& folder, const std::string& extension)
        {
            std::vector<KeptFile> files;
            if (!Directory::Exists(folder))
            {
                return files;
            }

            for (const auto& path : Directory::GetFiles(folder, "*" + extension))
            {
                try
                {
                    files.push_back(KeptFile{path, File::Length(path), File::LastWriteTime(path)});
                }
                catch (const FileNotFoundException&)
                {
                    // Another game deleted it just now.
                    continue;
                }
            }

            return files;
        }

        // Deletes a file; false: it's in use.
        bool TryDelete(const std::string& path)
        {
            File::Delete(path);
            return !File::Exists(path);
        }

        // Two games writing the same texture don't share a part.
        const std::string& PartMark()
        {
            static const auto mark = std::format(".{:08x}", std::random_device{}());
            return mark;
        }
    }

    BlockCache::BlockCache(std::string folder, BlockKind kind, std::function<void(int)> compressing, long long budget)
        : _folder(std::move(folder)), _kind(kind), _compressing(std::move(compressing)), _budget(budget)
    {
    }

    std::string BlockCache::FolderIn(const std::string& userFolder) { return Path::Combine(userFolder, "cache", "textures"); }

    long long BlockCache::Size(const std::string& folder)
    {
        auto size = 0LL;
        for (const auto& file : Kept(folder, Extension))
        {
            size += file.Size;
        }

        return size;
    }

    void BlockCache::Clear(const std::string& folder)
    {
        for (const auto* extension : {Extension, PartExtension})
        {
            for (const auto& file : Kept(folder, extension))
            {
                TryDelete(file.Path);
            }
        }
    }

    void BlockCache::Prune(const std::string& folder, long long budget)
    {
        // Half written by a game that was closed.
        for (const auto& file : Kept(folder, PartExtension))
        {
            TryDelete(file.Path);
        }

        auto files = Kept(folder, Extension);
        std::ranges::sort(files, {}, &KeptFile::Used);
        auto size = Size(folder);
        for (const auto& file : files)
        {
            if (size <= budget)
            {
                return;
            }

            size -= TryDelete(file.Path) ? file.Size : 0;
        }
    }

    std::optional<HdImage> BlockCache::Get(std::span<const byte> png, const std::string& variant, const Decode& decode, const Relief& relief)
    {
        const auto name = std::format("{}-{}{}-v{}{}", Convert::ToHexStringLower(Sha256::HashData(png)),
            _kind == BlockKind::Bc7 ? "bc7" : "astc", variant, Version, Extension);
        auto blocks = _held[name].lock();
        if (blocks == nullptr)
        {
            blocks = Read(name);
        }

        if (blocks == nullptr)
        {
            auto image = decode();
            if (!image.has_value() || image->Frames != 1 || !TextureBlocks::Fits(image->Width, image->Height))
            {
                return image;
            }

            _compressed++;
            if (_compressing)
            {
                _compressing(_compressed);
            }

            try
            {
                const auto normals = relief ? relief(*image) : std::vector<byte>{};
                blocks = TextureBlocks::Compress(_kind, image->Width, image->Height, image->Rgba, normals);
            }
            catch (const std::exception& e)
            {
                // No memory, or an encoder that won't: the image as it was.
                Console::Error().WriteLine(std::format("Texture {}x{} not compressed: {}", image->Width, image->Height, e.what()));
                return image;
            }

            Write(name, *blocks);
        }

        _held[name] = blocks;
        HdImage result{blocks->Width(), blocks->Height(), 1, {}};
        result.Blocks = std::move(blocks);
        result.Name = name;
        return result;
    }

    void BlockCache::Finish()
    {
        _compressing = {};
        try
        {
            Prune(_folder, _budget);
        }
        catch (const std::exception& e)
        {
            if (!IsIOException(e))
            {
                throw;
            }

            Console::Error().WriteLine(std::format("Texture cache {}: {}", _folder, e.what()));
        }
    }

    std::shared_ptr<const TextureBlocks> BlockCache::Read(const std::string& name)
    {
        const auto path = Path::Combine(_folder, name);
        if (!File::Exists(path))
        {
            return nullptr;
        }

        try
        {
            if (File::Length(path) > TextureBlocks::MostBytes)
            {
                throw InvalidDataException("too large");
            }

            auto blocks = TextureBlocks::Parse(_kind, File::ReadAllBytes(path));
            // Used now: the last to be pruned.
            File::Touch(path);
            return blocks;
        }
        catch (const std::exception& e)
        {
            if (!IsReadError(e) && dynamic_cast<const std::bad_alloc*>(&e) == nullptr)
            {
                throw;
            }

            Console::Error().WriteLine(std::format("Texture cache {}: {}, made again", path, e.what()));
            return nullptr;
        }
    }

    void BlockCache::Write(const std::string& name, const TextureBlocks& blocks)
    {
        if (_failed)
        {
            return;
        }

        const auto path = Path::Combine(_folder, name);
        const auto part = path + PartMark() + PartExtension;
        try
        {
            // Whole or not at all: a game closed while writing leaves only the part.
            const auto bytes = blocks.Bytes();
            const auto size = static_cast<long long>(bytes.size());
            if (!MakeRoom(size))
            {
                return;
            }

            Directory::CreateDirectory(_folder);
            File::WriteAllBytes(part, bytes);
            File::Move(part, path, true);
            _written += size;
            *_size += size;
        }
        catch (const std::bad_alloc&)
        {
            // This one is made again the next time.
            return;
        }
        catch (const std::exception& e)
        {
            if (!IsIOException(e))
            {
                throw;
            }

            _failed = true;
            TryDelete(part);
            Console::Error().WriteLine(std::format("Texture cache {}: {}, textures aren't kept", _folder, e.what()));
        }
    }

    bool BlockCache::MakeRoom(long long bytes)
    {
        if (_written + bytes > _budget)
        {
            return false;
        }

        if (!_size)
        {
            _size = Size(_folder);
        }

        if (*_size + bytes > _budget)
        {
            Prune(_folder, _budget - bytes);
            _size = Size(_folder);
        }

        return *_size + bytes <= _budget;
    }
}
