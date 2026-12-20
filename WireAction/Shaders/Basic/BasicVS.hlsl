#include "../WorldMaterial.hlsli"

struct VertexInput
{
    float3 position : POSITION;
    float4 color : COLOR;
};

struct VertexOutput
{
    float4 position : SV_POSITION;
    float3 worldPosition : TEXCOORD1;
    float4 color : COLOR;
};

VertexOutput main(VertexInput input)
{
    VertexOutput output;

    // 3D座標を画面描画用座標へ変換
    output.position = mul(
        float4(input.position, 1.0f),
        worldViewProjection);

    output.color = input.color;
    output.worldPosition = mul(float4(input.position, 1.0f), world).xyz;

    return output;
}
