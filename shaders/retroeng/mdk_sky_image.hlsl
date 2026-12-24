// The sky from a mod's image of the panorama, any size: filtered with mips. As mdk_sky, else.

#define PANORAMA_TEXEL float4
#include "panorama.hlsli"

struct VertexOut
{
    float4 position : SV_Position;
    float3 direction : TEXCOORD0;
};

VertexOut vs_main(DrawVertex input)
{
    VertexOut output;
    output.position = mul(transform, float4(input.position, 1.0));
    output.direction = input.position;
    return output;
}

float4 ps_main(VertexOut input) : SV_Target
{
    float2 position = panorama_position(normalize(input.direction));
    // Held at the edge rows' middles: past them the sampler would take the other edge.
    float2 held = float2(position.x, clamp(position.y, 0.5, PANORAMA_HEIGHT - 0.5));
    float3 colour = panorama_texel(held, position);

    // A row's blend into the top and bottom colours.
    float3 top = palette_texture.Load(int3(TOP_COLOUR, 0, 0)).rgb;
    float3 bottom = palette_texture.Load(int3(BOTTOM_COLOUR, 0, 0)).rgb;
    colour = lerp(top, colour, saturate(position.y + 0.5));
    return panorama_colour(lerp(colour, bottom, saturate(position.y - PANORAMA_HEIGHT + 0.5)));
}
