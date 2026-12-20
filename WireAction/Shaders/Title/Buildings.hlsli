// TitleBuildings writes the bay and floor coordinates in COLOR.rg, a seed in
// COLOR.b and the surface type in COLOR.a (6 trim, 7 office, 8 glass, 9 hedge, 10 wide bay).
float RoomValue(float2 cell, float seed)
{
    float3 v = frac(float3(cell,seed)*float3(.1031,.11369,.13787));
    v += dot(v,v.yzx+19.19);
    return frac((v.x+v.y)*v.z);
}

float WindowMask(float2 border, float2 inset, float2 pixel)
{
    float2 edge = saturate((border-inset)/pixel+.5);
    return edge.x*edge.y;
}

// The opening, recessed frame and fabric sit at different depths. Their
// apparent offsets are measured in window widths, not in screen pixels.
float2 RecessOffset(float3 p, float3 normal)
{
    float3 view = normalize(titleEye.xyz-p);
    float3 tangent = float3(-normal.z,0,normal.x);
    float2 slope = float2(dot(view,tangent),view.y) / max(.30,abs(dot(view,normal)));
    return clamp(.053*slope,-.13,.13);
}

// Alpha is the occupancy and dusk fade. The window pattern stays fixed as
// the camera moves, with gentler light behind the left-hand labels.
float4 RoomLight(float3 p, float room)
{
    float start = .12+.72*frac(13*room);
    float lit = smoothstep(.74,.84,room)*smoothstep(start,start+.15,windows);
    float3 lamp = lerp(float3(1,.67,.36),float3(1,.91,.68),frac(41*room));
    float brightness = p.x<0 ? lerp(.44,1,smoothstep(32,75,p.z)) : 1;
    return float4(lamp*brightness,lit);
}

float3 OfficeGlass(float3 p, float3 coords, float2 pane, float2 offset, float2 pixel,
                   float sunny, float side, float panes, out float3 spill)
{
    float2 cell = floor(coords.xy);
    float seed = round(coords.z);
    float room = RoomValue(cell,seed);
    float decor = RoomValue(cell+float2(9,37),seed+11);
    float shade = RoomValue(cell.yx+float2(13,42),seed+2);
    float detail = 1-smoothstep(.025,.085,max(pixel.x,pixel.y));

    // One layout per room, shared between daylight, dusk and lit windows.
    float2 inner = pane-.36*offset;
    float edge = min(inner.x,1-inner.x);
    float curtain = step(.77,decor)*saturate(.5+(.15+.30*shade-edge)/pixel.x);
    float blind = (step(.48,decor)-step(.77,decor))*saturate(.5+(inner.y-.70+.51*shade)/pixel.y);
    float folds = (abs(frac(inner.x*8)-.5)-.25)*.16;
    float slats = smoothstep(.24,.46,abs(frac(inner.y*15)-.5));
    float fabric = 1+detail*(curtain*folds-blind*.14*slats);
    float cover = curtain+blind;
    float3 cloth = lerp(float3(.50,.555,.608),float3(.83,.79,.70),shade)*fabric;
    float3 roomColor = lerp(float3(.063,.145,.217),float3(.284,.503,.668),.27+.56*room+.18*sunny);
    roomColor = lerp(roomColor,cloth,cover*.84);

    // Break up the sky reflection with the silhouette of the opposite block.
    float column = floor((p.x*.83-p.z*.56+2.1)/1.55);
    float roof = .10+.34*RoomValue(float2(column,1),seed);
    float silhouette = saturate(.5+(pane.y-roof)/pixel.y);
    float highlight = saturate(.5+(pane.y-.21*pane.x-.38-.14*room)/pixel.y);
    float3 sky = lerp(float3(.13,.30,.44),float3(.52,.74,.91),.12+.40*silhouette+.45*highlight);
    float3 glass = lerp(roomColor,sky,.21+.23*side+.06*sunny);
    float across = frac(panes*(pane.x-.04)/.92);
    float gleam = saturate(.5+(.007-abs(pane.y-.702+.081*across))/pixel.y);
    glass += float3(.20,.218,.232)*gleam*step(.48,room)*step(.24,across)*detail*sun;
    glass *= lerp(ambient.rgb*1.12,ambient.rgb+direct.rgb*.47,sun);

    // The blinds filter the light, but their stripes stop at the window frame.
    float4 lamp = RoomLight(p,room);
    float transmission = (1-.24*curtain-.35*blind)*fabric;
    glass = lerp(glass,lamp.rgb*(.69+.31*pane.y)*transmission,lamp.a);
    spill = lamp.rgb*lamp.a;
    float shadeTop = smoothstep(.045,.18,1-pane.y);
    float shadeEdge = smoothstep(.045,.12,min(pane.x,1-pane.x));
    return glass*(.66+.34*shadeTop)*(.87+.13*shadeEdge);
}

float3 OfficeFacade(float3 p, float3 normal, float3 coords, float2 pixel, bool wideBay,
                    float3 stone, float sunny)
{
    float2 local = frac(coords.xy);
    float2 border = min(local,1-local);
    // Widen the piers on three-bay walls while keeping the same glass width.
    float2 size = float2(wideBay ? .574*.75 : .574,.698);
    float2 q = (local-.5)/size+.5;
    float2 px = pixel/size;
    float2 offset = RecessOffset(p,normal);
    float2 pane = q-offset;
    float2 inside = min(pane,1-pane);
    float opening = WindowMask(min(q,1-q),0,px);
    float frame = opening*WindowMask(inside,float2(.032,.023),px);
    float glazing = opening*WindowMask(inside,float2(.060,.049),px);

    float3 wall = stone*(1-.19*saturate(.5+(.061-border.y)/pixel.y));
    float3 reveal = stone*(.63+.10*sunny)*lerp(.54,1,smoothstep(.01,.10,1-q.y));
    reveal = lerp(reveal,stone*1.02,1-smoothstep(.015,.06,q.y));
    float3 metal = lerp(float3(.085,.138,.19),float3(.239,.29,.331),sunny*sun);
    metal *= .46+.54*sun;
    float3 surround = lerp(lerp(wall,reveal,opening),metal,frame);
    float sill = saturate(.5+(.023-abs(q.y+.025))/px.y)*saturate(.5+(.56-abs(q.x-.5))/px.x);
    float shadow = saturate(.5+(.020-abs(q.y+.066))/px.y)*saturate(.5+(.54-abs(q.x-.505))/px.x);
    surround = lerp(surround,stone*1.065,sill)*(1-.21*shadow);

    float panes = p.x<0 ? 2 : 3;
    float3 spill;
    float3 glass = OfficeGlass(p,coords,pane,offset,px,sunny,abs(normal.x),panes,spill);
    float2 outside = max(abs(q-.5)-.5,0);
    float rim = 1-smoothstep(0,.025,dot(outside,outside));
    surround += spill*(.11*rim+.14*sill);
    float bar = abs(frac((pane.x-.04)/.92*panes+.5)-.5)/panes;
    float vertical = saturate(.5+(.014-bar)/px.x);
    float horizontal = saturate(.5+(.012-abs(pane.y-.739))/px.y);
    float3 sash = lerp(metal,stone,.12+.18*sunny)+.085*spill;
    float3 result = lerp(surround,lerp(glass,sash,max(vertical,horizontal)),glazing);
    float average = smoothstep(.15,.46,max(pixel.x,pixel.y));
    return lerp(result,lerp(stone,glass,size.x*size.y*.90),average);
}

float3 TowerFacade(float3 p, float3 coords, float2 pixel, float3 stone, float sunny)
{
    float2 uv = coords.xy;
    float2 local = frac(uv);
    float2 border = min(local,1-local);
    float room = RoomValue(floor(uv),round(coords.z));
    float2 inset = float2(.012,.025);
    float opening = WindowMask(border,inset,pixel);
    float glazing = WindowMask(border,inset+float2(.025,.037),pixel);
    float pane = (local.x-inset.x)/(1-2*inset.x);
    const float panes = 2;
    float bars = abs(frac(pane*panes+.5)-.5)/panes;
    const float barWidth = .010;
    float mullion = saturate(.5+(barWidth-bars)*(1-2*inset.x)/pixel.x);
    // Two bands of reflected sky, broken up by the opposite roofline.
    float roof = RoomValue(float2(floor(uv.x*4),0),round(coords.z));
    float reflection = smoothstep(.38,.42,local.y-.22*local.x-.24*roof);
    float band = smoothstep(.43,.46,local.y-.30*local.x-.10*room);
    float3 glass = lerp(float3(.085,.265,.405),float3(.22,.57,.76),
        .15+.28*room+.20*sunny+.27*reflection+.23*band);
    glass += float3(.06,.14,.20)*(.7+.3*sign(p.x+2));
    glass *= 1-.27*smoothstep(.74,.79,local.y);
    glass *= lerp(float3(.31,.37,.46),ambient.rgb+.43,sun);
    // A short reflected strip on some upper panes; fade it out at distance.
    float across = frac(panes*pane);
    float lineHeight = local.y+.10*across;
    float strip = saturate(.5+(.009-abs(lineHeight-.775))/pixel.y);
    glass += .53*strip*step(.43,room)*step(.27,across)*sun*saturate(1-18*pixel.y);
    float4 lamp = RoomLight(p,room);
    glass = lerp(glass,lamp.rgb*(.69+.31*local.y),lamp.a);

    float3 frame = lerp(float3(.08,.15,.22),stone,.22*sunny);
    float3 wall = stone*(1-.19*saturate(.5+(.061-border.y)/pixel.y));
    float jamb = saturate(.5+(.032-abs(border.x-inset.x))/pixel.x);
    wall *= 1-.12*jamb;
    float3 result = lerp(lerp(wall,frame,opening),glass,glazing);
    result = lerp(result,lerp(frame,stone,.18),mullion*glazing);
    // Beyond a few pixels per bay the pattern reads better as a mean colour.
    return lerp(result,lerp(stone,glass,.85),smoothstep(.18,.52,max(pixel.x,pixel.y)));
}

float3 ShadeBuilding(float3 p, float3 normal, float4 color, float3 light)
{
    float facing = abs(normal.z);
    float sunSide = smoothstep(-.16,.16,sign(p.x)*light.x);
    float sunny = lerp(.36+.58*saturate(dot(normal,light)),sunSide,facing);
    // A diagonal shadow from the next block crosses the sunny street fronts.
    float edge = abs(p.x)-p.y*abs(light.x)+light.y*4;
    sunny *= 1-.60*facing*smoothstep(6.1,6.25,edge);
    // Retain the difference between the shaded and sunny sides at midday.
    float noon = smoothstep(.50,.92,light.y);
    sunny = lerp(sunny,.14+.61*sunny,noon);
    sunny *= smoothstep(2,14,p.y);
    float3 stone = ambient.rgb*float3(1.22,1.13,1.08) + direct.rgb*sun*float3(.45,.27,.05)*sunny;
    stone *= .93+.07*smoothstep(3,20,p.y);
    float3 surface;
    int material = (int)round(color.a);
    float2 pixel = max(fwidth(color.rg),.0001);
    if (material == 9) {
        float leaf = RoomValue(floor(p.xy*9+p.z*float2(5,9)),1);
        surface = color.rgb*(.80+.46*leaf)*(ambient.rgb+.55*sun*direct.rgb);
    } else if (material == 8) {
        surface = TowerFacade(p,color.rgb,pixel,stone,sunny);
    } else if (material == 7 || material == 10) {
        surface = OfficeFacade(p,normal,color.rgb,pixel,material == 10,stone,sunny);
    } else {
        surface = color.rgb*stone*lerp(1.23,1.60,saturate(-normal.y));
    }

    // Cool haze separates the silhouettes without bleaching the evening lights.
    float depth = length(p.xz);
    float fog = .82*smoothstep(24,213,depth);
    // Leave the centre tower a little clearer than the skyline behind it.
    fog *= .65+.35*smoothstep(174,192,depth);
    float3 haze = lerp(horizon.rgb,float3(.69,.86,1),sun*smoothstep(.64,.78,horizon.g));
    return lerp(surface,haze,fog);
}
