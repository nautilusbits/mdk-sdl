#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "formats/Glb.h"
#include "game/mods/ModCatalog.h"
#include "game/mods/ModFiles.h"

namespace Mdk::Formats
{
    class Model;
}

namespace Mdk::Game::Mods
{
    class BlockCache;
    class ModelSwap;
    class ModSkin;

    // The enabled mods' model replacements for a level (ModelSwap): per model, the first mod's
    // models/LEVELn/NAME.glb, else its models/NAME.glb (names ignore case). Read at the level's load;
    // a broken file keeps the original (and says why).
    class ModModels
    {
    public:
        static constexpr const char* FolderName = "models";

        // The models replaced, by name.
        const std::vector<std::string>& Found() const { return _found; }

        static std::shared_ptr<ModModels> Load(const std::vector<std::shared_ptr<ModFiles>>& mods, int level,
            const std::vector<std::shared_ptr<Formats::Model>>& models, BlockCache* blocks = nullptr);

        // The first mod's whole model over a model's parts (ModSkin: Kurt in the fall), or null.
        static std::shared_ptr<ModSkin> Skin(const std::vector<std::shared_ptr<ModFiles>>& mods, int level, const Formats::Model& model);

        // The first mod's model of a name with its own animations (ModSkin: Kurt in the levels), or null.
        static std::shared_ptr<ModSkin> Animated(const std::vector<std::shared_ptr<ModFiles>>& mods, int level, const std::string& name,
            BlockCache* blocks = nullptr);

        std::shared_ptr<ModelSwap> Of(const Formats::Model& model) const;

    private:
        static constexpr const char* Extension = ".glb";
        static constexpr char Separator = '/';

        // Keyed by the model (C#: by reference).
        std::unordered_map<const Formats::Model*, std::shared_ptr<ModelSwap>> _swaps;
        std::vector<std::string> _found;

        // A mod's models by name: the level's folder first.
        static std::map<std::string, ModFile, FolderLess> Files(const std::shared_ptr<ModFiles>& mod, int level);

        // A file read as Swap (ModelSwap, ModSkin); null when broken or naming no part (and says why).
        template <typename Swap>
        static std::shared_ptr<Swap> Read(const ModFile& path, const Formats::Model& model, BlockCache* blocks);

        // What `make` makes of a file; null when broken (and says why).
        template <typename Made>
        static std::shared_ptr<Made> Make(const ModFile& path, const std::function<std::shared_ptr<Made>(const Formats::Glb::Scene&)>& make);
    };
}
