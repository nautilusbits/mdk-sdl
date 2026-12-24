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

// Palette indices, or a mod's image.
#ifndef PANORAMA_TEXEL
#define PANORAMA_TEXEL float
#endif

COMBINED_SAMPLER(0) Texture2D<PANORAMA_TEXEL> panorama_texture : register(t0, space2);
COMBINED_SAMPLER(0) SamplerState panorama_sampler : register(s0, space2);
COMBINED_SAMPLER(1) Texture2D<float4> palette_texture : register(t1, space2);
COMBINED_SAMPLER(1) SamplerState palette_sampler : register(s1, space2);

// The engine's tone curve: light up to the knee is kept, brighter rolled off.
#define KNEE 0.6
// The brightest the curve is undone for (white itself would take endless light).
#define NEAR_WHITE 0.99

// A panorama's sRGB colour for the scene. The enhanced look's scene goes through the tone curve,
// which would grey the white of the sky and of the snow in it: undone here, white stays white.
float4 panorama_colour(float3 srgb)
{
    float4 colour = scene_colour(float4(srgb, 1.0));
    if (material_frame.z == 0)
    {
        return colour;
    }

    float room = 1.0 - KNEE;
    float3 light = min(colour.rgb, NEAR_WHITE);
    float3 undone = KNEE - room * log((1.0 - light) / room);
    return float4(light.r > KNEE ? undone.r : light.r, light.g > KNEE ? undone.g : light.g,
        light.b > KNEE ? undone.b : light.b, 1.0);
}

// Where in the panorama a direction looks (columns and rows, not rounded).
float2 panorama_position(float3 direction)
{
    float pixels_per_radian = WRAP_WIDTH / TAU;
    float azimuth = atan2(direction.x, direction.y);
    float elevation = asin(clamp(direction.z, -1.0, 1.0));
    float column = fmod(fmod(azimuth * pixels_per_radian + PANORAMA_OFFSET, WRAP_WIDTH) + WRAP_WIDTH, WRAP_WIDTH);
    return float2(column, HORIZON_ROW - elevation * pixels_per_radian);
}

// The columns past the wrap width, the first ones again (Dti's SkyWrapExtra).
#define WRAP_EXTRA 4

// A mod's image at a position; `smooth_position` changes evenly between pixels but for the seam,
// whose jump would take the smallest mip.
float3 panorama_texel(float2 position, float2 smooth_position)
{
    float2 size = float2(WRAP_WIDTH + WRAP_EXTRA, PANORAMA_HEIGHT);
    float2 across = ddx(smooth_position);
    float2 down = ddy(smooth_position);
    across.x -= WRAP_WIDTH * round(across.x / WRAP_WIDTH);
    down.x -= WRAP_WIDTH * round(down.x / WRAP_WIDTH);
    float4 texel = panorama_texture.SampleGrad(panorama_sampler, position / size, across / size, down / size);
    return texel.rgb;
}

int panorama_index(int column, int row)
{
    int wrapped = (column % int(WRAP_WIDTH) + int(WRAP_WIDTH)) % int(WRAP_WIDTH);
    return int(round(panorama_texture.Load(int3(wrapped, row, 0)).x * 255.0));
}
