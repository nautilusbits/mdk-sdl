// The sky: the original blits a panorama as a 2D backdrop. It scrolls horizontally with the yaw
// (the wrap width for 360 degrees) and vertically with the pitch, the horizon row at eye level;
// above and below it the screen is filled with top and bottom colours. Drawn as a box around the
// eye, first and without depth: insets see it through their own cameras. The enhanced look filters it.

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

// A pixel's colour; above and below the panorama, the top and bottom colours.
float3 sky_pixel(int column, int row)
{
    int index;
    if (row < 0)
    {
        index = TOP_COLOUR;
    }
    else if (row >= PANORAMA_HEIGHT)
    {
        index = BOTTOM_COLOUR;
    }
    else
    {
        index = panorama_index(column, row);
    }

    return palette_texture.Load(int3(index, 0, 0)).rgb;
}

float4 ps_main(VertexOut input) : SV_Target
{
    float2 position = panorama_position(normalize(input.direction));

    // The enhanced look blends the 4 nearest pixels, each through the palette.
    if (SAMPLING == SAMPLING_LINEAR)
    {
        position -= 0.5;
        int2 cell = int2(floor(position));
        float2 f = frac(position);
        float3 top = lerp(sky_pixel(cell.x, cell.y), sky_pixel(cell.x + 1, cell.y), f.x);
        float3 bottom = lerp(sky_pixel(cell.x, cell.y + 1), sky_pixel(cell.x + 1, cell.y + 1), f.x);
        return scene_colour(float4(lerp(top, bottom, f.y), 1.0));
    }

    return scene_colour(float4(sky_pixel(int(position.x), int(floor(position.y))), 1.0));
}
