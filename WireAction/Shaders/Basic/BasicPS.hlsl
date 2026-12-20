#include "../WorldMaterial.hlsli"

struct PixelInput
{
    float4 position : SV_POSITION;
    float3 worldPosition : TEXCOORD1;
    float4 color : COLOR;
};

float4 main(PixelInput input) : SV_TARGET
{
    return ApplyDistanceFog(input.color, input.worldPosition);
}
