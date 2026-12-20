#include "../WorldMaterial.hlsli"

Texture2D colorTexture : register(t0);
SamplerState colorSampler : register(s0);

cbuffer LightBuffer : register(b1)
{
    float3 lightDirection;
    float lightPadding;

    float4 lightColor;
    float4 ambientColor;
    float4 rimEyeAndStrength;
};

struct PixelInput
{
    float4 position : SV_POSITION;
    float3 worldPosition : TEXCOORD1;
    float3 worldNormal : NORMAL;
    float2 textureCoordinate : TEXCOORD0;
};

float4 main(
    PixelInput input) : SV_TARGET
{
    const float3 normal =
        normalize(input.worldNormal);

    // 光が向かってくる方向と法線の内積
    const float brightness =
        saturate(
            dot(
                normal,
                -lightDirection));

    const float4 textureColor =
        colorTexture.Sample(
            colorSampler,
            input.textureCoordinate);

    const float4 diffuse =
        lightColor *
        brightness;

    const float4 finalLight =
        ambientColor +
        diffuse;

    float4 shaded = textureColor * saturate(finalLight);
    if (rimEyeAndStrength.w > 0)
    {
        float3 toEye = rimEyeAndStrength.xyz - input.worldPosition;
        float facing = saturate(dot(normal, toEye * rsqrt(max(dot(toEye,toEye), 1e-5))));
        float rim = pow(1 - facing, 3) * smoothstep(-.22, .55, dot(normal, -lightDirection));
        shaded.rgb += lightColor.rgb * rimEyeAndStrength.w * rim;
    }
    return ApplyDistanceFog(shaded, input.worldPosition);
}
