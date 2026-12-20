// Project a soft, stylised skyline onto the glass. Use a broad silhouette
// instead of reflecting individual windows, especially at grazing angles.
float3 SkylineReflection(float2 q, float level)
{
    float column = floor(q.x / 36);
    float x = frac(q.x / 36) * 36 - 18;
    float shape = Hash(float2(column,17));
    float height = 39 + 96*shape;
    float halfWidth = 10 + 5*frac(shape*9);
    float edge = max(abs(x)-halfWidth,q.y-height);
    float crown = max(abs(x)-halfWidth*.57,q.y-height-8);
    float skyline = 1 - smoothstep(-1.45,1.45,min(edge,crown));
    float3 sky = lerp(float3(.075,.155,.26),float3(.47,.73,.93),smoothstep(-.31,.57,level));
    float3 block = lerp(float3(.026,.069,.128),float3(.16,.29,.38),saturate(.9*shape+.25*level));
    block *= .78 + .22*smoothstep(-1,1,x+halfWidth*.43);
    return lerp(sky,block,skyline*.81);
}

// Glass is lit in linear space. Keep the silhouette in the reflection,
// tint it with the low sun, then let the reflected sky fade to indigo.
float3 PortGlassLight(float3 sky, float3 reflection)
{
    float towardSun = saturate(dot(reflection,PortSkySun));
    float sunGlow = pow(towardSun,12);
    sky = lerp(sky,sky*float3(1.06,.89,.84)+float3(.30,.14,.066)*sunGlow,PortMorning);
    sky = lerp(sky,sky*float3(.85,.43,.48)+float3(.083,.022,.017)
                     +float3(1.38,.50,.12)*sunGlow,PortDusk);
    return lerp(sky,sky*float3(.038,.072,.143),PortNight);
}

// A room's colour and switch-on time stay fixed to its pane, never the camera.
float3 PortRoomLight(float seed)
{
    float occupied = smoothstep(.83,.87,seed);
    float on = smoothstep(.03,.29,PortLamps - (1-seed)*3.9);
    float3 lamp = lerp(float3(.45,.205,.061),float3(.89,.67,.34),frac(seed*37));
    return lamp * (on*occupied);
}
