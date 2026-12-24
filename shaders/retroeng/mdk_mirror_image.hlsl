// Mirrors from a mod's image of the panorama: as mdk_mirror, filtered.

#define PANORAMA_TEXEL float4
#include "panorama.hlsli"

struct VertexOut
{
    float4 position : SV_Position;
    float3 surface : TEXCOORD0;
};

VertexOut vs_main(DrawVertex input)
{
    VertexOut output;
    output.position = mul(transform, float4(input.position, 1.0));
    output.surface = mul(world, float4(input.position, 1.0)).xyz;
    return output;
}

float4 ps_main(VertexOut input) : SV_Target
{
    float2 position = panorama_position(normalize(input.surface - camera_position.xyz));
    float row = fmod(fmod(position.y + ROW_SHIFT, PANORAMA_HEIGHT) + PANORAMA_HEIGHT, PANORAMA_HEIGHT);
    return panorama_colour(panorama_texel(float2(position.x, row), position));
}
