// Forgets the depth of what is drawn before it (the back band: another arena), so all drawn after
// covers it: a box around the eye at the far end of the depth range, its colour transparent.

#include "draw.hlsli"

float4 vs_main(DrawVertex input) : SV_Position
{
    return mul(transform, float4(input.position, 1.0)).xyww;
}

float4 ps_main() : SV_Target
{
    return float4(0.0, 0.0, 0.0, 0.0);
}
