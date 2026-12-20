#include "Evening.hlsli"
float4 main(float4 pos:SV_POSITION,float3 dir:TEXCOORD0):SV_TARGET{return float4(HarborSky(normalize(dir)),1);}
