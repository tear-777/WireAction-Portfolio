#include "../WorldMaterial.hlsli"

struct VertexInput
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 textureCoordinate : TEXCOORD0;
};

struct PixelInput
{
    float4 position : SV_POSITION;
    float3 worldPosition : TEXCOORD1;
    float3 worldNormal : NORMAL;
    float2 textureCoordinate : TEXCOORD0;
};

PixelInput main(
    VertexInput input)
{
    PixelInput output;

    output.position =
        mul(
            float4(input.position, 1.0f),
            worldViewProjection);

    output.worldNormal =
        normalize(
            mul(
                input.normal,
                (float3x3) world));

    output.textureCoordinate =
        input.textureCoordinate;
    output.worldPosition = mul(float4(input.position, 1.0f), world).xyz;

    return output;
}
