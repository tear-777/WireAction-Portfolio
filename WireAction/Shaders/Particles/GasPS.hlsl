float hash(float2 p) { return frac(sin(dot(p,float2(127.1,311.7)))*43758.5453); }
float noise(float2 p)
{
    float2 i=floor(p),f=frac(p); f=f*f*(3-2*f);
    return lerp(lerp(hash(i),hash(i+float2(1,0)),f.x),lerp(hash(i+float2(0,1)),hash(i+1),f.x),f.y);
}
float4 main(float4 position:SV_POSITION,float2 uv:TEXCOORD0,float4 parameters:TEXCOORD1):SV_TARGET
{
    float age=parameters.x;
    float n=noise(uv*3.5+parameters.z+float2(age*1.4,-age*2));
    if(parameters.w>1.5)
    {
        float side=pow(saturate(1-uv.x*uv.x),2);
        float ends=1-smoothstep(.55,1,abs(uv.y));
        return float4(1,.79,.51,parameters.y*side*ends*(.8+.2*n));
    }
    float detail=noise(uv*7-parameters.z+age);
    float density=saturate((1-dot(uv,uv))*(.65+.55*n)-.12*(1-detail));
    float envelope=smoothstep(0,.08,age)*(1-smoothstep(.15,1,age));
    float alpha=density*density*envelope*parameters.y;
    float3 tint=lerp(float3(.66,.70,.73),float3(.94,.96,.97),n);
    if(parameters.w>.5) tint=lerp(float3(.82,.60,.37),float3(1,.92,.74),n);
    return float4(tint,alpha);
}
