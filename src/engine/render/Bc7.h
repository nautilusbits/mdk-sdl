#pragma once

// BC7 blocks for the PC's GPUs: 4 x 4 RGBA8 texels in 16 bytes, a quarter of
// the memory. Two of the format's modes, the better one a block:
//
//   mode 6: one line of 16 colours through all four channels (a picture)
//   mode 5: 4 steps along a line of three channels, 4 of its own for the
//           fourth: red or green (a normal's x and y go their own ways)

#include <cstdint>
#include <vector>

namespace Mdk::Engine::Render::Bc7 {

constexpr int block_side = 4;
constexpr int block_bytes = 16;

/// Encodes 4 x 4 RGBA8 texels, rows top-down, into 16 bytes.
void encode_block(const std::uint8_t* texels, std::uint8_t* block);

/// Encodes an RGBA8 image of whole blocks, rows top-down.
std::vector<std::uint8_t> encode(const std::uint8_t* rgba, int width, int height);

}  // namespace Mdk::Engine::Render::Bc7
