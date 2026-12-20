cbuffer TitleDaylight : register(b2)
{
    float4 horizon, zenith, ambient, direct, towardLight;
    float sun, stars, windows, shafts;
    float4 footContacts[2];
    float4 condenserCenter, condenserHalfSize;
    float4 titleEye;
    float4 launchers[2]; // xyz spool center, w world radius. Zero for other skins.
};
