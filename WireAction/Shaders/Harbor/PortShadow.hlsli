Texture2D<float> sunDepth : register(t11);
SamplerComparisonState sunFilter : register(s9);

// Project onto the island plane once, in metres from the centre of the map.
float3 SunProjection(float3 p)
{
    float2 foot = p.xz - p.y * PortSun.xz / PortSun.y;
    return float3(foot / float2(1570,2170), .98 - p.y / 320);
}
float Shade(float3 p, float3 n, float dist)
{
    // Keep shadows in contact with the bases of short poles on the pavement.
    float bias = .37 - .295 * (1-smoothstep(.15,.55,p.y)) * saturate(n.y);
    float3 q = SunProjection(p + n * bias + float3(0,.035,0));
    if (any(abs(q.xy) > 1)) return 0;
    float2 uv = q.xy * float2(.5,-.5) + .5;
    // Collapse the four taps to one before switching to the distant filter.
    [branch] if (dist >= 235) return sunDepth.SampleCmpLevelZero(sunFilter,uv,q.z);
    uint w,h;
    sunDepth.GetDimensions(w,h);
    float2 radius = (1-smoothstep(135,235,dist)) / max(float2(w,h),1);
    float2 a = float2(.48,.22) * radius;
    float2 b = float2(-.22,.48) * radius;
    return .25 * (sunDepth.SampleCmpLevelZero(sunFilter,uv+a,q.z)
                + sunDepth.SampleCmpLevelZero(sunFilter,uv-a,q.z)
                + sunDepth.SampleCmpLevelZero(sunFilter,uv+b,q.z)
                + sunDepth.SampleCmpLevelZero(sunFilter,uv-b,q.z));
}
