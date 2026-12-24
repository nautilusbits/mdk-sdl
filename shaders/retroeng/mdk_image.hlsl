// A mod's image on a model, unlit: filtered texels, times the material's colour, plus the
// parameters (the fall's palette effects: whitening, the red of death). The blended pass uses its
// cover, times the colour's; it comes premultiplied.

#include "draw.hlsli"

COMBINED_SAMPLER(0) Texture2D<float4> image : register(t0, space2);
COMBINED_SAMPLER(0) SamplerState image_sampler : register(s0, space2);

struct VertexOut
{
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

VertexOut vs_main(DrawVertex input)
{
    VertexOut output;
    output.position = mul(transform, float4(input.position, 1.0));
    output.uv = input.uv;
    return output;
}

float4 ps_main(VertexOut input) : SV_Target
{
    float4 texel = image.Sample(image_sampler, input.uv);
    float3 colour = texel.rgb / max(texel.a, 1.0 / 255.0);
    return scene_colour(float4(saturate(colour * material_colour.rgb + material_parameters.rgb), texel.a * material_colour.a));
}
