#include "../WorldMaterial.hlsli"
#include "Evening.hlsli"
#ifdef PORT_ISLAND
#include "PortLighting.hlsli"
#include "WestCorners.hlsli"
#include "PortStreets.hlsli"

#include "PortGardens.hlsli"

// PortCityRenderer::ShipWater. Only moving vessels are absent from the baked depth map.
struct Hull
{
    float4 originAndBow;
    float4 sizeAndSpeed;
};
cbuffer ShipWater : register(b7)
{
    uint hullCount;
    float4 hullBounds;
    Hull hulls[8];
};

// Project the hull onto the moving surface and break up its wake using the
// same wave field as the sky reflection. The leading end follows signed speed.
float2 VesselShadowAndWake(float2 p, float ripple, float swell)
{
    float2 result = 0;
    [loop] for (uint k=0; k<hullCount; ++k)
    {
        Hull hull = hulls[k];
        float2 delta = p-hull.originAndBow.xy;
        float2 forward = hull.originAndBow.zw;
        float2 side = float2(forward.y,-forward.x);
        float4 size = hull.sizeAndSpeed;
        float along = dot(delta,forward);
        float across = dot(delta,side);
        if (abs(across)>size.x+17 || abs(along)>size.y+18) continue;

        // A soft capsule avoids a second dynamic shadow map for distant ships.
        float2 offset = delta + PortSun.xz * (.46*size.z / PortSun.y);
        float end = max(0,abs(dot(offset,forward))-size.y+size.x);
        float d = length(float2(dot(offset,side),end));
        float shade = 1-smoothstep(.78*size.x,1.16*size.x,d+ripple);

        // Short breakers against the flare, feeding the spray and long wake
        // in PortWake.hlsl. Match the tapered waterline of the model.
        float fraction = along / size.y;
        float width = abs(across)+swell*2+ripple*1.35;
        float bow = smoothstep(.50,1,fraction);
        float edge = size.x*(1-.78*bow*bow);
        float wash = 1-smoothstep(.65,3.8,abs(width-edge));
        float breaker = abs(width - size.x * (.63 + 2.05*(.91-fraction)));
        wash += (1-smoothstep(.24,3.3,breaker))*smoothstep(.20,.72,fraction);
        wash *= 1-smoothstep(.91,1.045,abs(fraction));
        wash += .67*(1-smoothstep(.45,1.04,width/size.x))*smoothstep(.90,.97,-fraction)
                 *(1-smoothstep(1,1.12,-fraction));
        wash *= saturate(.72+ripple+.6*swell)*smoothstep(.20,3.6,size.w);
        result = max(result,float2(shade,wash));
    }
    return result;
}

float3 PortWater(float3 p, float3 dir, float dist, float shade)
{
    // Break up the sky reflection with crossing ripples. Remove the smallest
    // waves first so that the sun glitter doesn't alias when seen from above.
    float2 wind = float2(.78*p.x+.626*p.z, .78*p.z-.626*p.x) + PortDrift.zw;
    float ripple = Noise(wind*float2(.33,1.28))-.5;
    float swell = Noise(wind*float2(.129,.407)+ripple*.24)-.5;
    float foam = 0;
    [branch] if (p.y < 0 && dist < 700 && all(p.xz>=hullBounds.xy) && all(p.xz<=hullBounds.zw))
    {
        float2 ship = VesselShadowAndWake(p.xz,ripple,swell)*(1-smoothstep(470,700,dist));
        shade = max(shade,ship.x);
        foam = ship.y;
    }
    float detail = 1-smoothstep(90,340,dist);
    float2 slope = lerp(float2(swell,swell*.63),float2(swell+.53*ripple,swell-.75*ripple),detail);
    slope *= 1-smoothstep(320,680,dist);
    float3 refl = reflect(dir,normalize(float3(.17*slope.x,1,.21*slope.y)));
    float fresnel = pow(1-saturate(-dir.y),3);
    float3 base = lerp(float3(.044,.359,.435),float3(.165,.149,.289),PortDusk);
    base = lerp(base,float3(.018,.091,.212),PortNight);
    float3 c = lerp(base,PortSky(refl),.12+.49*fresnel+.153*PortDusk);
    float sun = saturate(dot(refl,PortSkySun));
    c += float3(1,.822,.527)*(1-shade)*(.31*pow(sun,58)+.75*pow(sun,350))*PortSunVisibility;
    float stripe = saturate(dot(normalize(refl.xz + .00001), normalize(PortSkySun.xz + .00001)));
    c += float3(1,.44,.105)*PortDusk*PortSunVisibility*pow(stripe,175)*
         (.29+.88*smoothstep(-.35,.32,swell+ripple))*(1-smoothstep(.28,.88,-dir.y));
    // The park pond lies above sea level and has a shallow turquoise shelf.
    if(p.y>=0) {
        float depth=length((p.xz-float2(-358,110))/float2(84,53));
        c=lerp(c,float3(.12,.57,.53),(.28+.34*smoothstep(.65,.99,depth))*(1-.86*PortNight));
        c+=float3(.31,.34,.25)*smoothstep(.964,.999,depth+slope.x*.012)*(1-.78*PortNight);
    }
    c *= lerp(1,float3(.58,.74,.82),shade*(1-PortNight));
    // Reflect two heights of lights. Stretch their broken highlights down the
    // viewing direction, without a second render of the city.
    [branch] if (PortLamps > 0 && p.y < 0)
    {
        float2 alongView = dir.xz / max(.043,-dir.y);
        float2 water = p.xz + slope * 2;
        float broken = .38*swell + .62*ripple;
        float low = PortLampLight(water + alongView * (8+12*broken)).r;
        float high = PortLampLight(water + alongView * (34+59*broken)).g;
        high += .67*PortLampLight(water + alongView * (49-76*broken)).g;
        float sparkle = .14+.77*smoothstep(-.26,.35,swell-ripple);
        c += float3(1,.707,.303)*PortLamps*(low+high)*sparkle*(1-smoothstep(230,570,dist));
    }
    float3 whitecap = lerp(float3(.84,.98,1),float3(.41,.63,.89),PortNight);
    return lerp(c,whitecap,saturate(.84*foam));
}

// Road vertices carry local cross-street and longitudinal distances and half-width.
// Use the same markings on diagonal avenues and trimmed approach strips.
float3 PortRoad(float3 metric, float distanceToEye)
{
    float u=abs(metric.x), v=metric.y, width=metric.z;
    float pixel=max(fwidth(metric.x),.02);
    float edge=width-u;
    float3 road=float3(.26,.285,.31)*(.94+.08*Noise(metric.xy*.4));
    float fade=1-smoothstep(95,360,distanceToEye);
    float lanes=max(1,round((width-1.5)/4.0));
    float spacing=(width-1.4)/lanes;
    float dash=1-smoothstep(.22,.27,abs(frac(v/9)-.5));
    float mark=WestStrip(u-spacing*round(u/spacing),.102,pixel)*dash*
               step(1.0,u)*step(2.2,edge);
    float border=WestStrip(edge-1.32,.13,pixel);
    road=lerp(road,float3(.94,.916,.84),saturate(mark+border)*fade*.84);
    road=lerp(road,float3(.55,.55,.54),1-smoothstep(.65,.75,edge));
    return lerp(road,float3(.94,.72,.39),WestStrip(u,.11,pixel)*dash*fade);
}
#endif
float4 main(float4 pos:SV_POSITION,float3 p:TEXCOORD1,float4 color:COLOR):SV_TARGET{
    int mat=(int)round(color.a);float3 c=color.rgb;
    float3 face=cross(ddx(p),ddy(p));float3 n=face*rsqrt(max(dot(face,face),1e-16));
    float3 delta=p-fogOriginAndStart.xyz;float dist=length(delta);float3 dir=delta/max(dist,.001);
#ifdef PORT_ISLAND
    float shade=Shade(p,n,dist);
    if(mat==14) {
        // HarborGeometry supplies the roof height in green only on curved
        // towers. Keep the launch pillars and the ground-floor shop fronts.
        float3 surface;
        if(color.g>1 && p.y>=5) surface=CurvedTower(p,n,dir,round(color.g),shade);
        else surface=WestCorner(p,n,dist,shade);
        return PortAtmosphere(surface,dir,dist,p.y);
    }
    PortPark(p,mat,c,dist);
    if(mat==21) c=CoastalPath(p,color.rgb,dist);
    if(mat>=16 && mat<=19) c=DistrictStreet(p,color.rgb,mat,dist);
    if(mat==20) c=BridgeSteps(p,color.rgb,n,dist);
    if(mat==2) c=PortRoad(color.rgb,dist);
#endif
    float3 emitted=0;
    if(mat==0){
#ifdef PORT_ISLAND
        c=PortWater(p,dir,dist,shade);
#else
        float detail=1-smoothstep(130,520,dist);
        float2 wave=sin(p.xz*float2(.58,.81)+float2(p.z,p.x)*.33+Noise(p.xz*.09)*3)*detail;
        float3 refl=reflect(dir,normalize(float3(wave.x*.065,1,wave.y*.10)));
        c=lerp(float3(.13,.32,.34),HarborSky(refl),.16+.59*pow(1-saturate(-dir.y),3));
        c+=float3(.49,.29,.105)*pow(saturate(dot(refl,HarborSun)),100);
#endif
    }else if(mat>=4&&mat<=6 && abs(n.y)<.55){
        float u=abs(n.x)>.55?p.z:p.x;float2 uv=float2(u,p.y)/(mat==4?float2(3.8,4.1):float2(2.8,3.6));
        float2 cell=frac(uv)-.5,aa=clamp(fwidth(uv),.006,.35);float x=abs(cell.x);
        float top=mat==4?.07+.22*sqrt(saturate(1-pow(x/.29,2))):.32;
        float edge=max(max(x-(mat==5?.44:.29),-.31-cell.y),cell.y-top);
        float glass=1-smoothstep(-aa.y,aa.y,edge);
        if(mat==4){
            float2 brick=float2(u*.84,p.y*2.7);brick.x+=.5*fmod(floor(brick.y),2);
            float2 mortar=min(frac(brick),1-frac(brick));
            c=lerp(c,float3(.72,.59,.45),.33*(1-smoothstep(.025,.085,min(mortar.x,mortar.y)))*(1-smoothstep(26,95,dist)));
        }
        float shadow=smoothstep(-.3,.26,cell.y);float warm=step(.945,Hash(floor(uv)));
        float3 pane=lerp(lerp(float3(.19,.27,.30),float3(.49,.57,.59),.25+.39*shadow+.15*sin(u*.12+p.y*.09)),float3(.83,.64,.41),warm*.65);
        float bars=1-smoothstep(.008,.034,min(x,abs(cell.y-.03)));
        c=lerp(c,pane*(1-.28*bars*(1-smoothstep(45,150,dist))),glass*(1-.46*smoothstep(70,480,dist)));
#ifdef PORT_ISLAND
        emitted = PortRoomLight(Hash(floor(uv))) * glass * (1-.68*bars) * (1-smoothstep(190,540,dist));
#endif
    }else if(mat==1){
        // The block grid leaves open streets midway between the building plots.
        float2 street=abs(frac((p.xz-4.)/59.)-.5)*59.;
        float toRoad=min(street.x,street.y);
        float pavement=smoothstep(4.8,5.2,toRoad);
        float grain=Noise(p.xz*.38);
        float3 asphalt=float3(.32,.34,.35)*(.93+.10*grain);
        float stripes=(1.-smoothstep(.10,.23,toRoad))*
            step(.52,frac((street.x<street.y?p.z:p.x)/9.))*(1.-smoothstep(50.,165.,dist));
        asphalt=lerp(asphalt,float3(.76,.69,.50),stripes*.7);
        c=lerp(asphalt,c*(.95+.08*grain),pavement);
        c=lerp(c,float3(.73,.70,.61),(1.-smoothstep(.10,.27,abs(toRoad-5.05)))*.7);
    }else if(mat==3 && n.y>.65 && p.y<.2){
#ifdef PORT_ISLAND
        float2 forecourt = p.xz + float2(667,1275);
        if(forecourt.x>=0 && forecourt.x<=96 && abs(forecourt.y)<=54.5)
            return PortAtmosphere(PortStreetGlow(PortStone(WestPaving(forecourt,dist),n,p.y,shade),p),dir,dist,p.y);
        if(abs(p.y)<.001) c=MarketPaving(p.xz,dist,c);
#endif
        float2 grout=abs(frac(p.xz/float2(2.2,1.15))-.5);
        c*=1.-.10*smoothstep(.43,.49,max(grout.x,grout.y))*(1.-smoothstep(18.,75.,dist));
    }
#ifdef PORT_ISLAND
    if(mat!=0) c = PortStreetGlow(PortStone(c,n,p.y,shade),p) + emitted;
    if(mat==12) c=lerp(c,float3(1,.80,.41),PortLamps);
    return PortAtmosphere(c,dir,dist,p.y);
#else
    if(mat!=0)c*=float3(.83,.85,.88)+saturate(dot(n,HarborSun))*float3(.27,.19,.09);
    return ApplyDistanceFog(float4(c,1),p);
#endif
}
