// Road paint shares the road triangles. The CPU splits the strips at real
// intersections so the pixel shader never has to search the street grid.
float PavingJoint(float2 metres, float2 size, float detail)
{
    float2 tile=metres/size;
    tile.x+=.5*fmod(abs(floor(tile.y)),2.);
    float2 joint=abs(frac(tile)-.5);
    float border=smoothstep(.425,.488,max(joint.x,joint.y));
    return 1+detail*((Hash(floor(tile))-.5)*.13-.16*border);
}

// Grass courts flank the bridge and give the market a green perimeter.
// This is shading on the original stone ground, including the routes through it.
float3 MarketPaving(float2 position,float dist,float3 stone)
{
    float2 m=position.yx+float2(2000,1400);
    if(m.x<1188 || m.x>1816 || m.y<1138 || m.y>1612) return stone;
    float2 centre=float2(m.x<1310 ? 1245 : m.x<1435 ? 1365 : m.x<1570 ? 1510 :
                         m.x<1694 ? 1632 : 1759, m.y<1255 ? 1159 : 1352);
    float2 halfSize=float2(centre.x==1365 ? 45 : 50,18);
    if(m.y>1380) {
        if(m.y<1585 && abs(m.x-1435)<118) return stone;
        if(abs(m.x-1435)<118) {
            centre=float2(1435+sign(m.x-1435)*67,1599);
            halfSize=float2(44,12);
        } else {
            centre.y=m.y<1504 ? 1446 : 1562;
            halfSize.y=m.y<1504 ? 52 : 45;
        }
    }
    float2 q=abs(m-centre);
    float2 d=q-halfSize;
    float edge=max(max(d.x,d.y),(d.x+d.y+5)*.7071);
    if(edge>0) return stone;
    float2 tile=floor(m/2.2);
    float3 path=float3(.773,.719,.633)*lerp(.94,1.025,Hash(tile));
    float border=abs(edge+3.7);
    path=lerp(path,float3(.36,.475,.454),1-smoothstep(.57,.73,border));
    float2 cut=q/halfSize;
    float bed=max(edge+5.7,4.2-min(q.x,q.y));
    bed=max(bed,2.3-abs(cut.x-cut.y)*halfSize.y);
    float3 grass=lerp(float3(.31,.48,.25),float3(.57,.645,.34),Noise(m*.18));
    float3 finish=lerp(grass,path,smoothstep(-.13,.13,bed));
    return lerp(finish,stone,smoothstep(335,560,dist));
}

// metric.x is signed across the road. Positive is the incoming side at a stop.
// metric.y is metres to the junction. A negative half width marks its centre.
float3 DistrictStreet(float3 p,float3 metric,int style,float dist)
{
    bool historic=style==17, freight=style==18, shore=style==19;
    float width=abs(metric.z), u=abs(metric.x), edge=width-u;
    float v=metric.y, px=max(fwidth(metric.x),.022);
    float detail=1-smoothstep(26,106,dist), fade=1-smoothstep(135,410,dist);
    float3 warm=float3(.90,.83,.69), white=float3(.94,.94,.88);
    float3 ink=historic ? warm : white;
    float3 gold=float3(1,.72,.29);
    float3 road=historic ? float3(.355,.344,.336) : freight ? float3(.315,.332,.35) :
                shore ? float3(.298,.352,.388) : float3(.265,.29,.33);
    road*=.955+.085*Noise(p.xz*.63);
    if(historic) road*=PavingJoint(p.xz,float2(.82,.44),detail);
    if(freight) road*=PavingJoint(p.xz,float2(4,3),detail*.65);
    if(metric.z<0) return road;

    float sidewalk=width>12 ? 3.95 : 2.18;
    float3 stone=historic ? float3(.73,.57,.44) : freight ? float3(.55,.56,.53) :
                 shore ? float3(.84,.803,.701) : float3(.69,.72,.735);
    float3 band=historic ? float3(.56,.295,.19) : freight ? float3(.83,.566,.18) :
                shore ? float3(.14,.58,.59) : float3(.17,.41,.472);
    float curb=edge-sidewalk;
    float walk=1-smoothstep(-.16,.08,curb);
    float corners=smoothstep(.35,1.05,v);
    float pavement=walk*corners;
    float3 tile=stone*PavingJoint(p.xz,historic ? float2(.69,.36):float2(1.45,.87),detail);
    tile=lerp(tile,band,WestStrip(curb+.73,.154,px)*fade);
    tile=lerp(tile,ink,WestStrip(curb+.19,.115,px)*fade);
    float crossing=step(1.1,v)*step(v,4.85);
    float warning=WestStrip(curb+.47,.254,px)*crossing;
    tile=lerp(tile,gold,warning*fade);
    float along=p.x+p.z;
    float usable=width-sidewalk-.48;
    float lanes=max(1,round(usable/3.65));
    float spacing=usable/lanes;
    float lane=u-spacing*round(u/spacing);
    float center=abs(lane);
    float moving=smoothstep(4.9,5.5,v);
    float dash=1-smoothstep(.206,.243,abs(frac(along/8)-.5));
    float stripe=WestStrip(lane,.096,px)*step(1.1,u)*step(.65,curb);
    float track=WestStrip(center-spacing*.5+.88,.28,px)*moving;
    road*=1-.068*fade*track;
    float sideLane=step(12,width)*step(0,curb)*step(curb,spacing+.48);
    road=lerp(road,band,sideLane*moving*(freight ? .21 : .52));
    float marks=max(stripe*max(dash,1-step(12,v)),WestStrip(curb-.48,.105,px));
    float median=width>12 ? WestStrip(u-.21,.091,px) : WestStrip(u,.11,px)*dash;
    road=lerp(road,gold,median*fade*moving);
    road=lerp(road,ink,marks*fade*moving*.88);
    if(freight) {
        float yellow=step(.5,frac((metric.x+along)*.57));
        road=lerp(road,gold,yellow*WestStrip(curb-.22,.19,px)*fade*moving);
    }
    // Dark inset, zebra crossing and stop line, with open areas for turning.
    road*=1-.12*crossing*fade;
    float bars=WestStrip(frac((u+.57)/1.14)-.5,.294,px/1.14);
    float stop=step(0,metric.x)*step(.38,curb)*WestStrip(v-5.74,.24,max(fwidth(v),.018));
    road=lerp(road,ink,max(stop,crossing*bars)*fade);
    return lerp(road,tile,pavement);
}

// Original bridge physics uses one solid box per tread. Shade the exposed
// sides in courses, retaining a contrasting nosing on each playable step.
float3 BridgeSteps(float3 p,float3 metric,float3 n,float dist)
{
    float detail=1-smoothstep(42,165,dist);
    float rim=metric.z-abs(metric.x);
    float3 result=0;
    if(abs(n.y)>.5) {
        float3 stone=lerp(float3(.65,.625,.55),float3(.36,.425,.45),step(1.15,rim));
        stone*=PavingJoint(float2(p.z,p.x),float2(1.6,1.16),detail);
        float trim=max(1-smoothstep(.12,.19,abs(rim-.74)),smoothstep(.46,.56,abs(metric.y))*.53);
        result=lerp(stone,float3(.97,.753,.34),trim);
    }
    else if(abs(n.z)<.5) result=float3(.42,.47,.47)*PavingJoint(float2(p.z,p.y),float2(2,1),detail);
    else {
        float3 c=float3(.548,.565,.55)*PavingJoint(p.xy,float2(2.25,1.12),detail);
        float column=abs(frac(p.x/9.28)-.5);
        c=lerp(c,float3(.206,.306,.343),max(1-step(.049,column),1-step(1.34,p.y)));
        result=lerp(c,float3(.86,.626,.30),1-smoothstep(.07,.12,abs(p.y-1.27)));
    }
    return result;
}
