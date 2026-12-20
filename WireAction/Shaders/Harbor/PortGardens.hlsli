// World-space paving shared by the base ground and the thin decorative
// surfaces. Identical shading at their overlap prevents distant flicker.
float3 TerraceStone(float2 q,float r,float dist)
{
    float fade=1-smoothstep(90,235,dist);
    float3 base=float3(.784,.72,.638)*PavingJoint(q,float2(2.55,1.31),fade);
    float border=abs(r-1);
    base=lerp(base,float3(.235,.45,.456),1-smoothstep(.78,.88,border));
    return lerp(base,float3(.96,.825,.55),1-smoothstep(.12,.19,abs(border-.90)));
}

void PortPark(float3 p,inout int mat,inout float3 c,float dist)
{
    if(p.y<-.001 || p.y>.205) return;
    float2 q=p.zx+float2(2000,1400);
    if(mat==3 && abs(p.y)<.001 && q.x>3386 && q.x<3705) {
        // Two fan-shaped inlays echo the wheel just behind the quay.
        float2 centre=q.x<3485 ? float2(3433,1944) : float2(3570,1950);
        float2 delta=q-centre;
        float r=length(delta);
        if(r<40) {
            mat=9;
            c=TerraceStone(q,r-30,dist);
            float fan=abs(frac(atan2(delta.y,delta.x)*2.54648+.5)-.5);
            float wedge=8+13*exp2(-fan*3.9);
            if(r<wedge) c=float3(.195,.465,.496);
            if(abs(r-wedge)<.38 || abs(r-8)<.38) c=float3(.913,.675,.36);
            if(r>32) c=lerp(c,float3(.778,.717,.624),smoothstep(32,40,r));
            return;
        }
        if((q.y>=1896 && q.y<1988 && q.x<3600) || (q.y>1138 && q.y<1173)) {
            float edge=q.y<1200 ? q.y-1138 : 1988-q.y;
            float2 t=q-float2(0,2*sin(q.x*.064));
            c=TerraceStone(t,abs(edge-5),dist);
            if(q.y<1200 && q.x>3495 && abs(edge-8)<4) c=float3(.41,.561,.31);
            return;
        }
    }
    float2 square=q-float2(1435,1490);
    if(all(abs(square+float2(.5,-4.5))<float2(108.5,90.5))) {
        float r=length(square);
        // Keep the original compass visible, including from the tower.
        clip(r-34.90);
        bool rim=r>52 && r<68;
        mat=rim ? 9 : 3;
        float angle=atan2(square.y,square.x);
        float3 gold=float3(.94,.756,.47);
        float fade=1-smoothstep(100,300,dist);
        if(rim) {
            float spokes=abs(frac(angle*(16/6.2831853)+.5)-.5)*22;
            float band=abs(r-60);
            c=lerp(float3(.315,.419,.44),float3(.45,.552,.54),1-smoothstep(5.7,6.1,spokes+band*.58));
            c*=PavingJoint(square,float2(2,1.1),fade);
            float inlay=min(abs(band-7.1),abs(band+spokes*.83-4.9));
            c=lerp(c,gold,1-smoothstep(.18,.39,inlay));
        }
        else {
            float2 feature=float2(abs(square.x)-73,square.y);
            c=TerraceStone(square,length(feature)-7,dist);
            float seam=abs(abs(square.x)-14);
            if(r>68 && seam<1.15) c=seam<.77 ? float3(.32,.51,.53) : gold;
            if(r<52) {
                float sector=floor(angle*9.55);
                float row=floor(r*1.5);
                c*=lerp(.955,1.045,Hash(float2(sector,row)));
                if(abs(r-36.8)<.35 || abs(r-50)<.21) c=float3(.36,.52,.51);
            }
            if(r>69 && (abs(square.y)>70 || abs(square.x)>76))
                c*=1-.075*step(4,fmod(abs(floor(square.x)+floor(square.y)),8));
        }
        return;
    }
    float2 court=q-float2(1503,1806);
    if(mat==3 && all(abs(court)<float2(45,42))) {
        c=TerraceStone(court,length(float2(court.x,abs(court.y)-27))-5,dist);
        if(abs(abs(court.x)-38)<.56 || abs(abs(court.y)-38)<.56)
            c=float3(.584,.37,.29);
        return;
    }
    float2 plot=q-float2(2181,965.5);
    float2 edge=abs(plot);
    if(any(edge>float2(197,223.5))) return;
    float2 pond=q-float2(2110,1042);
    float inner=length(pond/float2(53,84));
    float outer=length(pond/float2(63,94));
    if(inner<1) { mat=0; return; }
    float2 plaza=q-float2(2202,912);
    float radius=length(plaza);
    float course=abs(q.y-1001);
    if(course<10.5 && edge.x<191 && outer>1) {
        mat=9;
        c=lerp(float3(.42,.455,.426),float3(.192,.453,.446),smoothstep(5,5.6,course));
        if(abs(course-5.1)<.16 || abs(course-10)<.25) c=float3(.93,.856,.713);
        if(course<.107 && frac(q.x*.18)<.55) c=float3(.894,.743,.51);
        // Blend lanes into the pedestrian boardwalk before the pond.
        c=lerp(float3(.77,.68,.538),c,smoothstep(1.02,1.19,outer));
        return;
    }
    // Two curved loops connect the gates to the observation tower. Mown
    // stripes break up the large lawns without a grass mesh or new textures.
    float circuit=abs(length((plot-float2(12,0))/float2(156,193))-1)*156;
    float branch=abs(plaza.y-.32*plaza.x-12*sin(plaza.x*.027));
    float trail=min(circuit,branch);
    if(any(edge>float2(191,217.5)) || abs(q.x-2184)<7 || outer<=1 || radius<45 || trail<3.6) {
        mat=3;
        float fade=1-smoothstep(55,180,dist);
        if(outer<=1) {
            float board=frac(atan2(pond.y,pond.x)*70.028);
            c=lerp(float3(.754,.54,.356),float3(.844,.675,.454),.46+.44*sin(board*3.14));
            c*=1-.14*fade*smoothstep(.9,.99,board);
            if(outer>.986 || inner<1.017) c=float3(.406,.296,.252);
        }
        else if(radius<45) c=TerraceStone(plaza,radius-38,dist);
        else if(trail<3.6 && abs(q.x-2184)>7 && all(edge<float2(191,217.5)))
            c=lerp(float3(.81,.691,.504),float3(.93,.846,.648),smoothstep(2.84,3.24,trail));
        else {
            c=TerraceStone(q,30,dist);
            if(abs(abs(q.x-2184)-6)<.38) c=float3(.345,.509,.493);
        }
        return;
    }
    mat=11;
    float stripe=.45+.55*smoothstep(-.34,.34,sin(.29*plot.x+.108*plot.y));
    float grain=Noise(plot*.105);
    c=lerp(float3(.27,.451,.218),float3(.557,.668,.293),.16+.58*grain+.25*stripe);
    c*=.83+.17*smoothstep(3.6,4.4,trail);
}

// The position across the deck and the distance along the island are shared
// at every joint. No repeating tile border across a turn.
float3 CoastalPath(float3 p,float3 uv,float dist)
{
    float detail=1-smoothstep(38,150,dist);
    float along=uv.x, v=uv.y;
    float3 result=0;
    if(uv.z<.5) {
        float3 block=float3(.489,.539,.534)*PavingJoint(float2(along,p.y),float2(2.2,.86),detail);
        block*=.62+.38*smoothstep(-3.2,-.85,p.y);
        float pier=abs(frac(along/8)-.5)*8;
        if(pier<.35 || p.y>-.35) block=float3(.204,.312,.352);
        if(abs(p.y+.56)<.10) block=float3(.867,.666,.355);
        result=block;
    }
    else if(uv.z<1.5) {
        float3 tile=float3(.86,.788,.664)*PavingJoint(uv.xy,float2(1.51,.805),detail);
        if(v>4 && v<8) {
            float3 path=float3(.216,.518,.559);
            if(abs(v-6)<.072 && frac(along*.22)<.5) path=float3(.856,.838,.682);
            tile=path;
        }
        else if(abs(abs(v-6)-2.18)<.118) tile=float3(.975,.882,.661);
        else if(v<1.06 || v>13.35) tile=float3(.32,.396,.402);
        else if(v<3.54) {
            tile=float3(.72,.52,.339)*PavingJoint(uv.xy,float2(.32,2.4),detail);
        }
        result=tile;
    }
    else if(uv.z<2.5) result=p.y>1.2 ? float3(.802,.55,.245) : float3(.163,.289,.328);
    else result=float3(.685,.501,.365)*PavingJoint(uv.xy,float2(3.52,.32),detail);
    return result;
}
