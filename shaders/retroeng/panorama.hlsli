// The level's panorama for RetroEng's renderer, shared by the sky and the mirrors. MDK
// coordinates: Z up, the azimuth counted from +Y towards +X. Its numbers ride in the material:
//   colour:     wrap width, horizon row, offset, height
//   parameters: top colour, bottom colour (palette indices), row shift, sampling

#include "draw.hlsli"

#define TAU 6.28318530718
#define WRAP_WIDTH material_colour.x
#define HORIZON_ROW material_colour.y
#define PANORAMA_OFFSET material_colour.z
#define PANORAMA_HEIGHT material_colour.w
#define TOP_COLOUR int(material_parameters.x)
#define BOTTOM_COLOUR int(material_parameters.y)
// Mirrors: rows lower (MIRRLOW) or higher (MIRRHIGH) than the sky behind them.
#define ROW_SHIFT material_parameters.z
// The sky's sampling: nearest pixels (0) or filtered (1, the enhanced look).
#define SAMPLING int(material_parameters.w)
#define SAMPLING_LINEAR 1

COMBINED_SAMPLER(0) Texture2D<float> panorama_texture : register(t0, space2);
COMBINED_SAMPLER(0) SamplerState panorama_sampler : register(s0, space2);
COMBINED_SAMPLER(1) Texture2D<float4> palette_texture : register(t1, space2);
COMBINED_SAMPLER(1) SamplerState palette_sampler : register(s1, space2);

// Where in the panorama a direction looks (columns and rows, not rounded).
float2 panorama_position(float3 direction)
{
    float pixels_per_radian = WRAP_WIDTH / TAU;
    float azimuth = atan2(direction.x, direction.y);
    float elevation = asin(clamp(direction.z, -1.0, 1.0));
    float column = fmod(fmod(azimuth * pixels_per_radian + PANORAMA_OFFSET, WRAP_WIDTH) + WRAP_WIDTH, WRAP_WIDTH);
    return float2(column, HORIZON_ROW - elevation * pixels_per_radian);
}

int panorama_index(int column, int row)
{
    int wrapped = (column % int(WRAP_WIDTH) + int(WRAP_WIDTH)) % int(WRAP_WIDTH);
    return int(round(panorama_texture.Load(int3(wrapped, row, 0)) * 255.0));
}
