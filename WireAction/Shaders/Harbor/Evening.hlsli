static const float3 HarborSun=float3(-.32,.23,.919);
float Hash(float2 p){ return frac(sin(dot(fmod(p,740.),float2(127.1,311.7)))*43758.5453); }
float Noise(float2 p){
    float2 i=floor(p),v=frac(p);v=v*v*(3-2*v);
    return lerp(lerp(Hash(i),Hash(i+float2(1,0)),v.x),lerp(Hash(i+float2(0,1)),Hash(i+1),v.x),v.y);
}
float3 HarborSky(float3 d){
    float h=saturate(d.y),light=saturate(dot(d,HarborSun));
    float3 sky=lerp(float3(.96,.80,.66),float3(.34,.56,.72),sqrt(h));
    float2 p=d.xz/max(.14,h+.13)*3.5+float2(8,17);
    float bank=.60*Noise(p)+.27*Noise(p*2.1)+.13*Noise(p*4.3);
    sky=lerp(sky,float3(.94,.855,.74),smoothstep(.48,.75,bank)*smoothstep(.018,.20,h)*.68);
    return lerp(sky+float3(.16,.07,.015)*pow(light,22),float3(1,.96,.83),smoothstep(.99955,.99992,light));
}
