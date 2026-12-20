#include "WireVertex.hlsli"

cbuffer Frame : register(b0)
{
    float4x4 viewProjection;
    float3 eye;
    float padding;
};

struct WireVertexInput
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float3 tint : COLOR;
    float4 surface : TEXCOORD0;
    float2 fade : TEXCOORD1;
};

WireVertexOutput main(WireVertexInput input)
{
    WireVertexOutput output;
    output.position = mul(float4(input.position, 1), viewProjection);
    output.normal = input.normal;
    output.tint = input.tint;
    output.surface = input.surface;
    output.fade = input.fade;
    output.toEye = eye - input.position;
    return output;
}
