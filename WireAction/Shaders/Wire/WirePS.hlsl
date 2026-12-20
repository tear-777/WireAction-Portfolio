#include "WireVertex.hlsli"

float4 main(WireVertexOutput input) : SV_TARGET
{
    // Two opposed lays of cable. Fade each before its threads become subpixel.
    float2 turns = input.surface.x * 5.0 + input.surface.y * float2(34.0, -34.0);
    float2 resolution = 1.0 - smoothstep(.20, .50, fwidth(turns));
    if (input.surface.z > 1.5) return float4(input.tint, 1);

    float3 n = normalize(input.normal);
    float3 v = normalize(input.toEye);
    float3 reflected = reflect(-v, n);
    float sky = smoothstep(-.38, .52, reflected.y);
    float sun = saturate(dot(reflected, normalize(float3(-.4, .8, -.5))));
    float3 steel = lerp(float3(.24, .27, .32), float3(.71, .78, .85), sky);
    steel += .35 * pow(sun, 16.0);
    if (input.surface.z < .5)
    {
        float2 strands = cos(6.2831853 * turns);
        float2 grooves = smoothstep(.42, .98, strands) * resolution;
        steel *= 1.0 - .36 * grooves.x - .21 * grooves.y;
        steel += .10 * resolution.x * saturate(-strands.x);
        // Avoid a flickering specular highlight when the line is only one or two pixels wide.
        steel = lerp(float3(.54, .60, .67), steel, smoothstep(1.6, 4.5, input.surface.w));
    }
    // Convert the perspective-interpolated fraction back to distance along the projected chord.
    float t = input.fade.x;
    float projected = t * input.fade.y / lerp(1.0, input.fade.y, t);
    float opacity = 1.0 - smoothstep(.38, .90, projected);
    return float4(steel * input.tint, opacity);
}
