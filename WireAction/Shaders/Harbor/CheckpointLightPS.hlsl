// Keep the input registers in the same order as BasicVS.
float4 main(float4 position : SV_POSITION, float3 worldPosition : TEXCOORD1, float4 color : COLOR) : SV_TARGET
{
    if (color.b > 0.5)
    {
        float2 uv = color.rg;
        float checker = fmod(floor(uv.x) + floor(uv.y), 2.0);
        float2 footprint = fwidth(uv);
        checker = lerp(checker, 0.5, saturate(max(footprint.x, footprint.y)));
        return float4(lerp(float3(0.055, 0.075, 0.085), float3(1.0, 0.96, 0.84), checker), 1);
    }
    // Keep the lamps readable up close while their mount stays fixed to the bridge.
    float across = color.r - 0.5;
    float unitsPerPixel = length(float2(ddx(across), ddy(across)));
    // On light strips, green carries the mesh's stroke scale for the close-up pixel cap.
    float maxHalfWidthPixels = 8.0 * max(1.0, color.g);
    float halfWidth = clamp(maxHalfWidthPixels * unitsPerPixel, 0.00001, 0.5);
    clip(halfWidth - abs(across));
    float t = 0.5 + 0.5 * across / halfWidth;
    float3 gold = float3(1.0, 0.68, 0.13);
    float3 rim = float3(0.19, 0.13, 0.07);
    float3 band = lerp(rim, gold, smoothstep(0.10, 0.20, t));
    band = lerp(band, float3(1.0, 0.94, 0.75), smoothstep(0.66, 0.78, t));
    return float4(lerp(band, rim, smoothstep(0.88, 1.0, t)), 1);
}
