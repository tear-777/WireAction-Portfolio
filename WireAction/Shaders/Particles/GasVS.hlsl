cbuffer Frame : register(b0)
{
    float4x4 viewProjection;
    float4 cameraRight;
    float4 cameraUp;
};
struct Input { float4 centerSize:POSITION; float4 parameters:TEXCOORD0; uint vertex:SV_VertexID; };
struct Output { float4 position:SV_POSITION; float2 uv:TEXCOORD0; float4 parameters:TEXCOORD1; };
Output main(Input input)
{
    const float2 corners[6]={float2(-1,-1),float2(-1,1),float2(1,1),float2(-1,-1),float2(1,1),float2(1,-1)};
    float2 corner=corners[input.vertex];
    float size=input.centerSize.w*lerp(.45,2.8,input.parameters.x);
    float3 world=input.centerSize.xyz+(cameraRight.xyz*corner.x+cameraUp.xyz*corner.y)*size;
    if(input.parameters.w>1.5)
    {
        // The shaft stays aligned with the sunlight while its width faces the camera.
        float3 axis=normalize(float3(.30,-.57,-.76));
        float3 viewDirection=cross(cameraRight.xyz,cameraUp.xyz);
        float3 widthAxis=cross(axis,viewDirection);
        widthAxis=dot(widthAxis,widthAxis)>1e-5 ? normalize(widthAxis) : cameraRight.xyz;
        world=input.centerSize.xyz+size*(widthAxis*corner.x*.22+axis*corner.y);
    }
    Output o;
    o.position=mul(float4(world,1),viewProjection);
    o.uv=corner;
    o.parameters=input.parameters;
    return o;
}
