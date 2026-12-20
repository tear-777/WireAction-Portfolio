// VS b0 mirrors PortCityRenderer::EffectFrame. Fan and wake lists are
// culled independently: a ship may be hidden while its trail is still visible.
struct Fan
{
    float4 outletAndScale;
    float4 motion; // entry pulse, time offset, plume radius and height
};
struct Wake
{
    float4 originAndSpeed;
    float4 bowAndExtents; // heading in XZ, half beam, half length
    float4 stern[17];     // previous positions in XZ and their lateral axes
};
cbuffer VesselFrame : register(b0)
{
    float4x4 viewProjection;
    float4 eyeAndTime;
    Fan fans[8];
    Wake wakes[8];
};
