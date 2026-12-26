#include "game/mods/ModSounds.h"

#include <format>
#include <new>
#include <stdexcept>

#include "core/Console.h"
#include "core/IoErrors.h"
#include "game/mods/ModImages.h"

namespace Mdk::Game::Mods
{
    namespace
    {
        constexpr int ByteBits = 8;
        constexpr int ShortBits = 16;
    }

    std::shared_ptr<ModSounds> ModSounds::Open(const std::vector<std::shared_ptr<ModFiles>>& mods, int level)
    {
        auto sounds = std::make_shared<ModSounds>();
        const auto levelFolder = ModImages::LevelFolder(level) + Separator;
        const auto extension = std::string_view(Extension).size();
        for (const auto& mod : mods)
        {
            Index index;
            for (const auto& file : mod->List(FolderName))
            {
                if (!Str::EndsWithIgnoreCase(file, Extension))
                {
                    continue;
                }

                // "sounds/LEVEL3/HMO_8/SMASH.wav" is LEVEL3's "HMO_8/SMASH".
                const auto start = std::string_view(FolderName).size() + 1;
                const auto name = file.substr(start, file.size() - start - extension);
                if (Str::EqualsIgnoreCase(name.substr(0, levelFolder.size()), levelFolder))
                {
                    index.Level.try_emplace(name.substr(levelFolder.size()), ModFile{mod, file});
                }
                else if (name.find(Separator) == std::string::npos)
                {
                    index.Names.try_emplace(name, ModFile{mod, file});
                }
            }

            sounds->_mods.push_back(std::move(index));
        }

        return sounds;
    }

    const ModFile* ModSounds::FileOf(const std::string& name) const
    {
        for (const auto& mod : _mods)
        {
            for (const auto* files : {&mod.Level, &mod.Names})
            {
                const auto found = files->find(name);
                if (found != files->end())
                {
                    return &found->second;
                }
            }
        }

        return nullptr;
    }

    std::optional<Formats::Wav> ModSounds::Find(const std::string& name)
    {
        const auto* file = FileOf(name);
        if (file == nullptr)
        {
            return std::nullopt;
        }

        try
        {
            auto wav = Read(*file);
            const auto bytes = wav.Data.size() / (wav.BitsPerSample / ByteBits) * sizeof(float);
            if (_bytes + bytes > MaxBytes)
            {
                throw InvalidDataException(std::format("over the {} MB all sounds may take", MaxBytes >> 20));
            }

            _bytes += bytes;
            _found.push_back(name);
            return wav;
        }
        catch (const std::exception& e)
        {
            // A chunk cut short, or one too big for the memory, is a broken file too.
            const auto broken = IsReadError(e) || dynamic_cast<const std::out_of_range*>(&e) != nullptr
                || dynamic_cast<const std::bad_alloc*>(&e) != nullptr;
            if (!broken)
            {
                throw;
            }

            Console::Error().WriteLine(std::format("Mod sound {}: {}", file->ToString(), e.what()));
            return std::nullopt;
        }
    }

    Formats::Wav ModSounds::Read(const ModFile& file)
    {
        auto wav = Formats::Wav::Parse(file.Read());
        const auto pcm = wav && wav->Format == Formats::Wav::Pcm && (wav->BitsPerSample == ByteBits || wav->BitsPerSample == ShortBits);
        if (!pcm || wav->Data.size() < static_cast<size_t>(wav->Channels * wav->BitsPerSample / ByteBits))
        {
            throw InvalidDataException("not an 8 or 16-bit PCM WAV, mono or stereo");
        }

        if (wav->SampleRate < MinRate || wav->SampleRate > MaxRate)
        {
            throw InvalidDataException(std::format("{} Hz: from {} to {}", wav->SampleRate, MinRate, MaxRate));
        }

        const auto second = static_cast<size_t>(wav->SampleRate) * wav->Channels * (wav->BitsPerSample / ByteBits);
        if (wav->Data.size() > second * MaxSeconds)
        {
            throw InvalidDataException(std::format("longer than {} s", MaxSeconds));
        }

        return *wav;
    }
}
