cbuffer TransformBuffer : register(b0)
{
    matrix world;
    matrix worldViewProjection;
    float4 fogOriginAndStart;
    float4 fogColorAndStrength;
};

float4 ApplyDistanceFog(float4 color, float3 worldPosition)
{
    if (fogColorAndStrength.a <= 0.0f)
        return color;

    const float distanceFromPlayer = distance(worldPosition, fogOriginAndStart.xyz);
    const float ramp = smoothstep(0.0f, 240.0f, distanceFromPlayer - fogOriginAndStart.w);
    color.rgb = lerp(color.rgb, fogColorAndStrength.rgb, ramp * fogColorAndStrength.a);
    return color;
}
