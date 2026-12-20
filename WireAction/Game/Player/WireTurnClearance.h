#pragma once
#include <algorithm>
#include <array>
#include <vector>
#include "../../Engine/Physics/PhysicsWorld.h"

// Samples are displacements from the current body, including its vertical motion.
// A single query spans each chord, so thin corners between samples also count.
struct WireTurnClearance
{
    const PhysicsWorld& world;
    AxisAlignedBoundingBox body;
    ColliderId player;
    using Path = std::array<DirectX::XMFLOAT3, 8>;
    struct Tether
    {
        DirectX::XMFLOAT3 origin, anchor;
        ColliderId support;
    };

    template<class Predict>
    float SelectScale(Predict predict, const Tether* tether = nullptr) const
    {
        std::vector<ColliderId> hits;
        const auto clear = [&](const Path& path)
        {
            using namespace DirectX;
            const auto padding = XMVectorSet(.08f,0,.08f,0);
            const auto low = XMVectorSubtract(XMLoadFloat3(&body.minimum),padding);
            const auto high = XMVectorAdd(XMLoadFloat3(&body.maximum),padding);
            const auto occupied = [&](FXMVECTOR a, FXMVECTOR b) {
                AxisAlignedBoundingBox swept{};
                XMStoreFloat3(&swept.minimum, XMVectorAdd(low,XMVectorMin(a,b)));
                XMStoreFloat3(&swept.maximum, XMVectorAdd(high,XMVectorMax(a,b)));
                world.OverlapAabb(swept, hits, player, ToCollisionMask(CollisionLayer::World));
                return !hits.empty();
            };
            auto lo = XMVectorZero(), hi = lo;
            for (const auto& sample : path)
            {
                lo = XMVectorMin(lo,XMLoadFloat3(&sample));
                hi = XMVectorMax(hi,XMLoadFloat3(&sample));
            }
            if (!occupied(lo,hi)) return true;
            // The envelope of a diagonal chord can overlap the corner even
            // when the body passes it. Refine only those ambiguous intervals.
            const auto blocked = [&](auto&& self, FXMVECTOR a, FXMVECTOR b) -> bool
            {
                if (!occupied(a,b)) return false;
                if (XMVectorGetX(XMVector3LengthSq(XMVectorSubtract(b,a))) <= .15f*.15f)
                    return true;
                const auto mid = XMVectorLerp(a,b,.5f);
                return self(self,a,mid) || self(self,mid,b);
            };
            auto from = XMVectorZero();
            for (const auto& sample : path)
            {
                const auto to = XMLoadFloat3(&sample);
                if (blocked(blocked,from,to)) return false;
                from = to;
            }
            return true;
        };
        float firstClear = 0.f;
        for (float scale : {1.f, .8f, 1.2f, .55f, 1.45f, .3f, 1.7f, .1f, 1.9f, 2.3f, 2.7f})
        {
            const auto path = predict(scale);
            if (!clear(path)) continue;
            if (!tether) return scale;
            if (firstClear == 0.f) firstClear = scale;
            bool visible = true;
            for (size_t i = 1; visible && i < path.size(); i += 2)
            {
                using namespace DirectX;
                const auto point = XMVectorAdd(XMLoadFloat3(&tether->origin),XMLoadFloat3(&path[i]));
                const auto line = XMVectorSubtract(XMLoadFloat3(&tether->anchor),point);
                const float length = XMVectorGetX(XMVector3Length(line));
                if (length < .01f) continue;
                Ray ray{};
                XMStoreFloat3(&ray.origin,point);
                XMStoreFloat3(&ray.direction,XMVectorScale(line,1.f/length));
                PhysicsRaycastHit hit{};
                visible = !world.Raycast(ray,length,hit,player,ToCollisionMask(CollisionLayer::World)) ||
                    hit.colliderId == tether->support;
            }
            if (visible) return scale;
        }
        // If the line cannot stay clear, still prefer a route the body can fit.
        return firstClear > 0.f ? firstClear : 1.f;
    }
};
