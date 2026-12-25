#pragma once

#include <memory>
#include <string>
#include <vector>

#include "core/DotNet.h"

namespace Mdk::Engine::Render
{
    class TextureBlocks;
}

namespace Mdk::Game::HdTextures
{
    // An image replacing a texture for the renderer: Frames frames of Width x Height stacked
    // downwards, RGBA8 premultiplied (as its colour textures). Made from a mod's files (Mods.ModImages).
    struct HdImage
    {
        int Width = 0;
        int Height = 0;
        int Frames = 0;
        std::vector<byte> Rgba;
        // The image compressed for the GPU instead (Mods::BlockCache; Rgba is empty), and the name
        // images of the same content share.
        std::shared_ptr<const Engine::Render::TextureBlocks> Blocks = nullptr;
        std::string Name = {};

        // Lets the pixels go once they are on the GPU (a level's models hold hundreds of megabytes);
        // the size stays.
        void Release()
        {
            std::vector<byte>().swap(Rgba);
            Blocks = nullptr;
        }

        bool operator==(const HdImage&) const = default;
    };
}
