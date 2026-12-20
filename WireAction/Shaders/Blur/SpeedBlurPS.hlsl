Texture2D sceneTexture : register(t0);
SamplerState sceneSampler : register(s0);

cbuffer BlurBuffer : register(b0)
{
    float blurStrength;
    float centerRadius;
    int sampleCount;
    float aspectRatio;
    float windStrength;
    float windPhase;
    float2 windXY;
    float windZ;
    float clearWidth;
    float edgeFade;
    float forwardBias;
    int frontBlur;
    float texelHeight;
    float2 padding;
    float4 edgeWind; // left, right, bottom, top
};

struct PSInput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

// Evaluate only the lane containing this pixel. Each gust fades before respawning.
float windStreak(float2 uv)
{
    float2 p = uv - .5;
    float edge = smoothstep(.28,.43,max(abs(p.x),abs(p.y)));
    if (edge == 0 || windStrength < .001) return 0;
    bool lateralEdge = abs(p.x) > abs(p.y);
    float side = lateralEdge ? sign(p.x) : sign(p.y);
    float strength = lateralEdge ? (side < 0 ? edgeWind.x : edgeWind.y)
                                 : (side > 0 ? edgeWind.z : edgeWind.w);
    float across = lateralEdge ? uv.y : uv.x;
    float lane = floor(across*8);
    float seed = frac((lane+side*2.7+(lateralEdge ? 0 : 13.4))*.618034);
    float cycle = windPhase + seed*7;
    float age = frac(cycle);
    float jitter = frac(seed*37.7 + fmod(floor(cycle),256)*.3828125);
    float along = (lane+.25+.5*jitter)/8-.5;
    float2 origin = lateralEdge ? float2(side*(.37+.06*seed),along) : float2(along,side*(.37+.06*seed));
    float2 flow = origin*float2(aspectRatio,1)*windZ + float2(-windXY.x,windXY.y);
    float flowLength = length(flow);
    flow /= max(flowLength, .0001);
    float2 d = (p-origin)*float2(aspectRatio,1) - flow*((age-.5)*.12);
    float len = .012 + .042*strength;
    float axial = dot(d,flow)/len;
    float width = abs(dot(d,float2(-flow.y,flow.x)));
    float coverage = saturate(1-abs(axial))*saturate(1-width/max(texelHeight*1.4,.0008));
    return .48*edge*coverage*strength*(4*age*(1-age))*smoothstep(seed*.65,seed*.65+.3,strength)
        * smoothstep(.02,.05,flowLength);
}

float4 main(PSInput input) : SV_TARGET
{
    float2 center = float2(0.5f, 0.5f);
    float2 direction = input.uv - center;

    // 画面中央からの距離
    float2 correctedDirection =
        direction * float2(aspectRatio, 1.0f);

    float distanceFromCenter =
        length(correctedDirection);

    // 画面中央のブラーを抑える
    float mask = smoothstep(
        centerRadius,
        centerRadius + 0.35f,
        distanceFromCenter
    );

    // Horizontal distance is normalized from zero at the centre to one at either edge.
    float side = 2.0f * direction.x;
    float clearEnd = clearWidth + max(0.0f, sign(side) * forwardBias);
    float edgeMask = smoothstep(clearEnd, clearEnd + edgeFade, abs(side));
    float strength = blurStrength * (frontBlur != 0 ? max(edgeMask, mask) : edgeMask);

    float3 color = sceneTexture.Load(int3(int2(input.position.xy), 0)).rgb;
    // Forward travel expands from the centre. Sideways and downward travel
    // move the scenery across the screen along the actual view-space velocity.
    float2 travel = direction * windZ + .5 * float2(-windXY.x / aspectRatio, windXY.y);
    float2 trail = travel * strength;
    float pixels = length(trail * float2(aspectRatio, 1)) / texelHeight;
    int count = clamp((int)ceil(pixels) + 1, 2, clamp(sampleCount, 2, 32));
    // Keep widely spaced copies of the same roof or wire from becoming visible.
    trail *= min(1, 2.0 * (count - 1) / max(pixels, .001));
    if (pixels > .01)
    {
        [loop]
        for (int i = 1; i < count; ++i)
        {
            float t = (float)i / (count - 1);
            color += sceneTexture.SampleLevel(sceneSampler, input.uv - trail * t, 0).rgb;
        }
        color /= count;
    }

    return float4(lerp(color, float3(.88,.95,1), windStreak(input.uv)), 1);
}
