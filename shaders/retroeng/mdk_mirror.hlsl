// Mirrors (MIRRLOW...MIRRHIGH, D3D 0x471908): no reflection; the triangle shows the mirror
// panorama where the sky behind it would be, the row shift lower or higher. Rows wrap.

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
    float row = fmod(fmod(floor(position.y) + ROW_SHIFT, PANORAMA_HEIGHT) + PANORAMA_HEIGHT, PANORAMA_HEIGHT);
    int index = panorama_index(int(position.x), int(row));
    return scene_colour(float4(palette_texture.Load(int3(index, 0, 0)).rgb, 1.0));
}
