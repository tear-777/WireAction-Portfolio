#include "PortGlass.hlsli"

// Pixel coverage of a strip in metres. Thin mullions fade as they go subpixel.
float WestStrip(float offset, float halfWidth, float pixel)
{
    return saturate((halfWidth - abs(offset)) / pixel + .5) -
           saturate((-halfWidth - abs(offset)) / pixel + .5);
}

float3 WestPaving(float2 p, float dist)
{
    float2 cell = floor(p);
    float2 edge = abs(frac(p) - .5);
    float pattern = step(1.5, fmod(abs(cell.x + cell.y), 4));
    float border = step(.5, abs(frac((p.x + .5) / 11) - .5) * 1.1);
    float3 tint = lerp(float3(.66,.65,.63), float3(.75,.74,.73), pattern * .62 + .38 * Hash(cell));
    float seam = smoothstep(.46,.5,max(edge.x,edge.y));
    float3 surface = lerp(tint, float3(.40,.47,.50), border);
    return lerp(float3(.64,.64,.63), surface * (1 - .17*seam), 1-smoothstep(40,150,dist));
}

// The chords share world-space paving and flush skylights. No per-slice UV
// reset, even across the narrow end of the wedge.
float3 CurvedRoof(float2 p, float2 pixel, float style)
{
    float2 tile = p / 3.2;
    float2 joint = abs(frac(tile + .5) - .5) * 3.2;
    float seam = max(WestStrip(joint.x,.027,pixel.x), WestStrip(joint.y,.027,pixel.y));
    float3 deck = lerp(float3(.42,.49,.53), float3(.63,.66,.65), style);
    deck *= 1 - .18 * seam + .035 * (Hash(floor(tile)) - .5);

    float2 q = abs(frac(tile / 8 + style) - .5) * 25.6;
    float2 width = float2(4.8,3.2);
    float2 d = q - width;
    float aa = max(pixel.x,pixel.y);
    float edge = max(d.x,d.y);
    float surround = 1 - smoothstep(-aa,aa,edge-.43);
    float pane = 1 - smoothstep(-aa,aa,edge+.22);
    float3 frame = lerp(float3(.09,.15,.19),float3(.72,.73,.68),WestStrip(edge,.15,aa));
    float bar = abs(frac(q.x/1.6+.5)-.5)*1.6;
    float3 skylight = lerp(float3(.08,.24,.32),float3(.21,.41,.49),q.y/3.2);
    skylight = lerp(skylight,float3(.61,.70,.73),max(WestStrip(bar,.055,pixel.x),WestStrip(q.y,.09,pixel.y)));
    return lerp(deck,lerp(frame,skylight,pane),surround*(1-smoothstep(1.4,4.2,aa)));
}

float3 CurvedFacade(float3 p, float3 n, float3 ray, float roof, float3 pixel, float style, float shade)
{
    // Every level runs continuously round the stepped profile, finishing
    // with a full storey immediately below the coping.
    bool alongZ = abs(n.x)>abs(n.z);
    float u = alongZ ? p.z : p.x;
    float2 aa = float2(alongZ ? pixel.z : pixel.x,pixel.y);
    float detail = 1 - smoothstep(.19,.92,max(aa.x,aa.y));
    float ribbon = step(.54,style);
    float span = roof - 5 - 1.18;
    float pitch = span / max(1,round(span / (3.78 + .42*style)));
    float2 size = float2(2.04 + .39*ribbon,pitch);
    float2 grid = float2(u,p.y-5) / size;
    float2 pane = frac(grid) * size;
    float2 edge = min(pane,size-pane);
    float room = Hash(floor(grid*float2(.5,1)) + roof);
    float window = Hash(floor(grid) + 7);

    float3 r = reflect(ray,n);
    float2 projected = float2(u,p.y) + float2(alongZ ? r.z : r.x, r.y)*(48+23*style);
    float3 reflection = SkylineReflection(projected,r.y+p.y*.0025);
    float grazing = 1 - saturate(abs(dot(ray,n)));
    float3 illumination = PortDiffuse(n,p.y,shade);
    float3 glass = lerp(float3(.061,.154,.31),float3(.039,.314,.35),style)*illumination;
    glass *= .74 + .32*smoothstep(4,98,p.y) + detail*(.32*room+.14*window-.23);

    // Behind the reveal: dropped blinds, a recessed ceiling and a few lamps.
    float blind = step(.73,room)*smoothstep(pitch-2.38,pitch-1.98,pane.y);
    glass = lerp(glass,float3(.32,.40,.42)*illumination,blind*detail*.58);
    glass = lerp(glass,PortGlassLight(reflection,r),.36+.33*grazing*grazing);
    glass *= 1 - detail*.37*smoothstep(pitch-1.43,pitch-.38,pane.y);
    float lamp = WestStrip(pane.y-pitch+1.03,.069,aa.y)*WestStrip(pane.x-size.x*.5,.67,aa.x);
    glass += float3(.46,.265,.103)*step(.84,window)*detail*(.19+lamp)*(1-blind);
    glass += PortRoomLight(room) * (1-.67*blind) * (1-smoothstep(.8,2.4,aa.y));
    glass += .26*(1-shade)*pow(saturate(dot(r,PortSkySun)),56)*(1-PortNight);

    float3 ink = float3(.022,.054,.084)*illumination;
    float3 silver = float3(.70,.76,.78)*illumination;
    float3 champagne = float3(.94,.69,.35)*illumination;
    float sill = .20 + .23*ribbon;
    float frame = max(WestStrip(edge.x,.054,aa.x), WestStrip(edge.y,sill+.12,aa.y));
    glass = lerp(glass,ink,frame);
    glass = lerp(glass,lerp(silver*.42,silver*.83,ribbon),WestStrip(edge.y,sill,aa.y));
    float bay = 3 + ribbon;
    float post = (frac(grid.x/bay+.5)-.5)*bay*size.x;
    float halfPost = .24 - .154*ribbon;
    glass = lerp(glass,ink,WestStrip(post+.078,halfPost+.088,aa.x)*.74);
    glass = lerp(glass,silver,WestStrip(post,halfPost,aa.x));
    glass = lerp(glass,champagne,WestStrip(post-halfPost+.049,.045,aa.x));

    float stories = 4 + 2*ribbon;
    float belt = (frac(grid.y/stories+.5)-.5)*stories*pitch;
    glass = lerp(glass,ink,WestStrip(belt+.16,.90,aa.y));
    glass = lerp(glass,silver,WestStrip(belt,.52,aa.y));
    glass = lerp(glass,champagne,WestStrip(belt-.37,.093,aa.y));
    float cap = roof-p.y;
    glass = lerp(glass,ink,1-smoothstep(1.53-aa.y,1.53+aa.y,cap));
    glass = lerp(glass,champagne,WestStrip(cap-1.13,.12,aa.y));
    glass = lerp(glass,silver,1-smoothstep(.68-aa.y,.68+aa.y,cap));
    return pow(saturate(glass),1.0/2.2);
}

float3 CurvedTower(float3 p, float3 n, float3 ray, float roof, float shade)
{
    float style = frac(roof*.381966);
    float3 pixel = max(.009, fwidth(p));
    float3 surface;
    if (abs(n.y)>.55) surface = CurvedRoof(p.xz,pixel.xz,style)*sqrt(PortDiffuse(n,p.y,shade));
    else surface = CurvedFacade(p,n,ray,roof,pixel,style,shade);
    return surface;
}

float3 WestCorner(float3 p, float3 n, float dist, float shade)
{
    float3 ray = (p - fogOriginAndStart.xyz) / max(.01, dist);
    float3 light = PortDiffuse(n,p.y,shade);
    float3 stone = float3(.76,.73,.67) * light;
    if (abs(n.y) > .55)
        return pow(saturate(stone * .65), 1.0 / 2.2);

    // Project each step onto its wall axis, keeping floor heights continuous around corners.
    float u = abs(n.x) > abs(n.z) ? p.z : p.x;
    float2 pixel = max(.012, fwidth(float2(u, p.y)));
    float2 grid = float2(u / 1.8, (p.y - 5) / 3.8);
    float2 pane = frac(grid) * float2(1.8, 3.8);
    float variation = Hash(floor(grid));
    float detail = 1 - smoothstep(.35, 1.25, max(pixel.x, pixel.y));
    float3 r = reflect(ray, n);
    float3 reflected = lerp(float3(.018,.053,.085), float3(.34,.58,.82),
                            smoothstep(-.24,.52, r.y + p.y * .0025));
    float band = Noise((p.xz + r.xz * 44) * .067);
    reflected *= .58 + .42 * smoothstep(.22,.66, band + .36 * r.y);
    float3 glass = float3(.098,.21,.39) * light * (.85 + detail * (.3 * variation - .15));
    glass = lerp(glass, PortGlassLight(reflected,r), .23 + .45 * pow(1 - saturate(abs(dot(ray,n))), 3));
    glass += .28 * (1-shade) * pow(saturate(dot(r,PortSkySun)), 55)*(1-PortNight);
    glass *= 1 - .34 * smoothstep(2.65,3.6,pane.y) * detail;
    glass += float3(.14,.073,.026) * step(.947,variation) * detail;
    glass += PortRoomLight(variation) * (1-smoothstep(.8,2.4,pixel.y));

    float mullion = WestStrip(min(pane.x, 1.8-pane.x), .045, pixel.x);
    float post = (frac(grid.x / 3 + .5) - .5) * 5.4;
    float3 metal = float3(.026,.047,.078) * light;
    float3 brass = float3(.97,.59,.19) * (1-.82*PortNight);
    if (p.y < 5)
    {
        // Recessed storefronts, warm interior lighting and a teal fascia.
        glass = glass * .39 + float3(.21,.096,.028) * variation * smoothstep(.4,3.3,p.y);
        glass = lerp(glass, metal, max(mullion, WestStrip(p.y-3.1,.075,pixel.y)));
        glass = lerp(glass, float3(.014,.18,.19) * light, WestStrip(p.y-3.72,.48,pixel.y));
        glass = lerp(glass, brass, WestStrip(p.y-3.24,.052,pixel.y));
        glass = lerp(glass, stone, WestStrip(post,.34,pixel.x));
        glass = lerp(glass, metal, max(WestStrip(p.y,.28,pixel.y), WestStrip(p.y-4.6,.4,pixel.y)));
    }
    else
    {
        float sill = min(pane.y, 3.8-pane.y);
        glass = lerp(glass, metal, max(mullion, WestStrip(sill,.31,pixel.y)));
        glass = lerp(glass, stone * .77, WestStrip(sill,.18,pixel.y));
        glass = lerp(glass, stone, WestStrip(post,.145,pixel.x));
        glass = lerp(glass, stone * 1.35, WestStrip(post-.12,.027,pixel.x));
    }
    float belt = (frac(grid.y / 5 + .5) - .5) * 19;
    glass = lerp(glass, stone, WestStrip(belt,.36,pixel.y));
    glass = lerp(glass, brass, WestStrip(belt-.27,.067,pixel.y));
    return pow(saturate(glass), 1.0 / 2.2);
}
