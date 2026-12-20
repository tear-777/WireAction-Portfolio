#pragma once

#include "../../Engine/Physics/PhysicsWorld.h"
#include <algorithm>
#include <cmath>

// 通常飛行の次の射出候補だけを扱う。接続中の支点や操舵には触れない。
class NormalWireTargets
{
public:
    static float VesselReach(float reach)
    {
        return (std::max)(reach, (std::min)(3.f*reach, 240.f));
    }

    void Update(const PhysicsWorld& world, ColliderId ignored, const DirectX::XMFLOAT3& origin,
        const DirectX::XMFLOAT3& forward, float reach, float stickX, float stickY,
        float dt, PhysicsRaycastHit (&hits)[2], bool upwardShot)
    {
        const float delay = SwitchDelay(stickX, stickY, dt);
        for (int i = 0; i < 2; ++i) {
            auto& side = m_sides[i];
            auto& hit = hits[i];
            const auto current = side.current.WorldSurface(world);
            // 上昇を狙って射出した瞬間だけ、足元の候補より頭上の壁を優先する。
            const bool rising = upwardShot && current.point.y < origin.y &&
                hit.collision.point.y > origin.y;
            if (rising || hit.colliderId == InvalidColliderId || current.id == InvalidColliderId ||
                current.Near(hit)) {
                side.Select(world, hit);
                continue;
            }

            if (!side.pending.WorldSurface(world).Near(hit)) side.elapsed = 0.f;
            side.pending = Surface::Capture(world, hit);
            side.elapsed += dt;
            PhysicsRaycastHit previous{};
            if (side.elapsed >= delay || !current.Recheck(world, ignored, origin, forward,
                    i == 0 ? -1.f : 1.f, reach, hit, previous)) {
                side.Select(world, hit);
                continue;
            }
            // 表示と射出の両方に、今の位置から実際に届いた点を渡す。
            hit = previous;
        }
    }

private:
    struct Surface
    {
        ColliderId id = InvalidColliderId;
        DirectX::XMFLOAT3 point{};

        // Keep a pending marker on the moving surface during the switch delay.
        static Surface Capture(const PhysicsWorld& world, const PhysicsRaycastHit& hit)
        {
            using namespace DirectX;
            Surface surface{hit.colliderId, hit.collision.point};
            OrientedBoundingBox box;
            if (surface.id && world.GetOrientedBox(surface.id,box))
                XMStoreFloat3(&surface.point, XMVector3InverseRotate(
                    XMVectorSubtract(XMLoadFloat3(&surface.point),XMLoadFloat3(&box.center)), XMLoadFloat4(&box.orientation)));
            return surface;
        }

        Surface WorldSurface(const PhysicsWorld& world) const
        {
            using namespace DirectX;
            Surface surface=*this;
            OrientedBoundingBox box;
            if (id && world.GetOrientedBox(id,box))
                XMStoreFloat3(&surface.point, XMVectorAdd(XMLoadFloat3(&box.center),
                    XMVector3Rotate(XMLoadFloat3(&point), XMLoadFloat4(&box.orientation))));
            return surface;
        }

        bool Near(const PhysicsRaycastHit& hit) const
        {
            // 同じ壁でも上段と下段が交互に選ばれる。面に沿った小さな移動はそのまま通す。
            if (id != hit.colliderId) return false;
            const auto& p = hit.collision.point;
            const float x = p.x - point.x, y = p.y - point.y, z = p.z - point.z;
            const float radius = std::clamp(hit.collision.distance * .14f, 3.f, 10.f);
            return x*x + y*y + z*z <= radius*radius;
        }

        bool Recheck(const PhysicsWorld& world, ColliderId ignored, const DirectX::XMFLOAT3& origin,
            const DirectX::XMFLOAT3& forward, float sign, float reach,
            const PhysicsRaycastHit& candidate, PhysicsRaycastHit& result) const
        {
            const DirectX::XMFLOAT3 d{point.x-origin.x, point.y-origin.y, point.z-origin.z};
            const float along = d.x*forward.x + d.z*forward.z;
            const float across = sign * (d.x*forward.z - d.z*forward.x);
            // 通過済み・反対側・横に外れた点は残さない。通常探索の最大の広がりは2。
            if (along <= 0.f || across <= 0.f || across > 2.2f*along) return false;
            const auto& p = candidate.collision.point;
            const float ahead = (p.x-origin.x)*forward.x + (p.z-origin.z)*forward.z;
            if (along < 8.f && ahead > along + 12.f) return false;
            const float distance = std::sqrt(d.x*d.x + d.y*d.y + d.z*d.z);
            const auto layers = world.GetCollisionLayers(id);
            if (candidate.collision.distance > reach && (layers & ToCollisionMask(CollisionLayer::Vessel)))
                reach = VesselReach(reach);
            return distance >= 3.f && distance <= reach &&
                (layers & ToCollisionMask(CollisionLayer::WireAnchor)) &&
                world.Raycast({origin, d}, reach, result, ignored) && result.colliderId == id &&
                std::abs(result.collision.distance - distance) < .05f;
        }
    };
    struct Side
    {
        Surface current{}, pending{};
        float elapsed = 0.f;
        void Select(const PhysicsWorld& world, const PhysicsRaycastHit& hit)
        {
            current = Surface::Capture(world, hit);
            pending = {};
            elapsed = 0.f;
        }
    };
    Side m_sides[2]{};
    DirectX::XMFLOAT2 m_direction{};
    float m_held = 0.f;

    float SwitchDelay(float x, float y, float dt)
    {
        const float strength = std::hypot(x, y);
        if (strength < .6f) {
            m_direction = {};
            m_held = 0.f;
            return .12f;
        }
        x /= strength;
        y /= strength;
        // 前フレームでなく倒し始めの方向と比較し、回転中の通過入力を区別する。
        if (x*m_direction.x + y*m_direction.y < .94f) {
            m_direction = {x, y};
            m_held = 0.f;
        }
        m_held += dt;
        return m_held >= .075f ? .035f : .14f;
    }
};
