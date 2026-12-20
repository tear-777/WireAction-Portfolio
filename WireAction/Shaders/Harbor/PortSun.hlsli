// Direction of incoming sunlight in world space. The player projection and
// the baked city shadow must use the same ray, including the sign of Z.
#define PORT_SUN_RAY 0.52f, -1.0f, -1.32f
#ifdef __cplusplus
namespace PortIsland
{
    inline constexpr DirectX::XMFLOAT3 SunRay{PORT_SUN_RAY};
}
#else
static const float3 PortSun = normalize(-float3(PORT_SUN_RAY));
#endif
#undef PORT_SUN_RAY
