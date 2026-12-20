#include "WirePlaygroundScene.h"
#include "../Stage/TrainingCityObject.h"
#include "../Stage/PortIsland.h"

#include "../Objects/ColoredBoxObject.h"
#include "../../Engine/Core/Logger.h"

#include <algorithm>
#include <array>
#include <memory>
#include <utility>

bool WirePlaygroundScene::CreateTrainingCourses()
{
    // Open training square beyond the city, with an approach and optional wall tests.
    if (!AddGameObject(std::make_unique<ColoredBoxObject>(DirectX::XMFLOAT3(0, .01f, 170),
        DirectX::XMFLOAT3(90, .02f, 90), DirectX::XMFLOAT4(.12f, .22f, .25f, 1)))) return false;
    if (!AddGameObject(std::make_unique<ColoredBoxObject>(DirectX::XMFLOAT3(0, .03f, 115),
        DirectX::XMFLOAT3(6, .02f, 40), DirectX::XMFLOAT4(.2f, .55f, .65f, 1)))) return false;
    if (!AddBuilding({-18, 5, 122}, {4, 5, 5}) ||
        !AddBuilding({18, 6, 140}, {4, 6, 5}) ||
        !AddBuilding({43, 12, 175}, {2, 12, 15})) return false;
    // Isolated comparison lane, clear of the city and combat arena.
    for(float z:{-40.f,10.f,65.f}) {
        if(!AddBuilding({200,20,z},{5,20,8}) || !AddBuilding({240,24,z+10},{5,24,8}))return false;
    }
    if(!AddGameObject(std::make_unique<ColoredBoxObject>(DirectX::XMFLOAT3(220,.03f,0),
        DirectX::XMFLOAT3(4,.03f,180),DirectX::XMFLOAT4(.15f,.55f,.45f,1))))return false;
    // Turn right around this pillar into the gap between the exit buildings.
    if (!AddBuilding({236,12,-8},{2,12,2}) ||
        !AddBuilding({266,22,-5},{5,22,6}) || !AddBuilding({266,22,30},{5,22,6})) return false;
    if (!AddBuilding({568,15,568},{3,15,3})) return false;
    // Bridge lane: clear underside at y=31, open 52m span.
    if (!AddBuilding({220,32,140},{30,1,4}) ||
        !AddBuilding({192,15.5f,140},{2,15.5f,4}) ||
        !AddBuilding({248,15.5f,140},{2,15.5f,4})) return false;
    return true;
}

bool WirePlaygroundScene::CreateCityStage()
{
    if(m_harbor){
        auto island=std::make_unique<TrainingCityObject>(GetPhysicsWorld(),
            UsesPortIsland() ? PortIsland::Layout() : HarborIsland::Layout(),
            UsesPortIsland() ? TrainingCityObject::District::Port : TrainingCityObject::District::Default);
        m_city=island.get();
        return AddGameObject(std::move(island));
    }
    // -----------------------------------------
    // 床
    // -----------------------------------------

    m_floorColliderId =
        GetPhysicsWorld().AddBox(
            m_floorBounds,
            ToCollisionMask(
                CollisionLayer::World));

    if (m_floorColliderId == InvalidColliderId)
    {
        LOG_ERROR("Failed to create playground floor.");

        return false;
    }

    // -----------------------------------------
    // 床の表示
    // -----------------------------------------

    const DirectX::XMFLOAT3 floorCenter
    {
        (
            m_floorBounds.minimum.x +
            m_floorBounds.maximum.x
        ) * 0.5f,

        (
            m_floorBounds.minimum.y +
            m_floorBounds.maximum.y
        ) * 0.5f,

        (
            m_floorBounds.minimum.z +
            m_floorBounds.maximum.z
        ) * 0.5f
    };

    const DirectX::XMFLOAT3 floorSize
    {
        m_floorBounds.maximum.x -
            m_floorBounds.minimum.x,

        m_floorBounds.maximum.y -
            m_floorBounds.minimum.y,

        m_floorBounds.maximum.z -
            m_floorBounds.minimum.z
    };

    auto floorVisual =
        std::make_unique<ColoredBoxObject>(
            floorCenter,
            floorSize,
            DirectX::XMFLOAT4(
                0.12f,
                0.14f,
                0.17f,
                1.0f));

    if (!AddGameObject(
        std::move(floorVisual)))
    {
        LOG_ERROR(
            "Failed to create playground floor visual.");

        return false;
    }

    // -----------------------------------------
    // 建物
    // -----------------------------------------

    struct BuildingDefinition
    {
        DirectX::XMFLOAT3 center;
        DirectX::XMFLOAT3 halfExtents;
    };

    // 低層住宅（高さ8〜14）を中心に、6棟の高層ランドマークを残した市街地。
    // center.y = halfExtents.y とし、見た目と当たり判定の底面を地面に揃える。
    const std::array<BuildingDefinition, 28>
        buildingDefinitions
    {
        // -----------------------------------------
        // 内側の建物列
        // 中央に広い移動ルートを残す
        // -----------------------------------------

        BuildingDefinition
        {
            DirectX::XMFLOAT3(-14.0f, 4.0f, -55.0f),
            DirectX::XMFLOAT3(4.0f, 4.0f, 5.0f)
        },
        BuildingDefinition
        {
            DirectX::XMFLOAT3(14.0f, 5.0f, -55.0f),
            DirectX::XMFLOAT3(4.0f, 5.0f, 5.0f)
        },

        BuildingDefinition
        {
            DirectX::XMFLOAT3(-14.0f, 6.0f, -35.0f),
            DirectX::XMFLOAT3(4.0f, 6.0f, 5.0f)
        },
        BuildingDefinition
        {
            DirectX::XMFLOAT3(14.0f, 4.5f, -35.0f),
            DirectX::XMFLOAT3(4.0f, 4.5f, 5.0f)
        },

        BuildingDefinition
        {
            DirectX::XMFLOAT3(-14.0f, 5.5f, -15.0f),
            DirectX::XMFLOAT3(4.0f, 5.5f, 5.0f)
        },
        BuildingDefinition
        {
            DirectX::XMFLOAT3(14.0f, 7.0f, -15.0f),
            DirectX::XMFLOAT3(4.0f, 7.0f, 5.0f)
        },

        BuildingDefinition
        {
            DirectX::XMFLOAT3(-14.0f, 4.0f, 5.0f),
            DirectX::XMFLOAT3(4.0f, 4.0f, 5.0f)
        },
        BuildingDefinition
        {
            DirectX::XMFLOAT3(14.0f, 5.0f, 5.0f),
            DirectX::XMFLOAT3(4.0f, 5.0f, 5.0f)
        },

        BuildingDefinition
        {
            DirectX::XMFLOAT3(-14.0f, 6.0f, 25.0f),
            DirectX::XMFLOAT3(4.0f, 6.0f, 5.0f)
        },
        BuildingDefinition
        {
            DirectX::XMFLOAT3(14.0f, 20.0f, 25.0f),
            DirectX::XMFLOAT3(5.0f, 20.0f,  6.0f)
        },

        BuildingDefinition
        {
            DirectX::XMFLOAT3(-14.0f, 5.5f, 45.0f),
            DirectX::XMFLOAT3(4.0f, 5.5f, 5.0f)
        },
        BuildingDefinition
        {
            DirectX::XMFLOAT3(14.0f, 7.0f, 45.0f),
            DirectX::XMFLOAT3(4.0f, 7.0f, 5.0f)
        },

        BuildingDefinition
        {
            DirectX::XMFLOAT3(-14.0f, 4.0f, 65.0f),
            DirectX::XMFLOAT3(4.0f, 4.0f, 5.0f)
        },
        BuildingDefinition
        {
            DirectX::XMFLOAT3(14.0f, 5.0f, 65.0f),
            DirectX::XMFLOAT3(4.0f, 5.0f, 5.0f)
        },

        BuildingDefinition
        {
            DirectX::XMFLOAT3(-14.0f, 6.0f, 85.0f),
            DirectX::XMFLOAT3(4.0f, 6.0f, 5.0f)
        },
        BuildingDefinition
        {
            DirectX::XMFLOAT3(14.0f, 24.0f, 85.0f),
            DirectX::XMFLOAT3(5.0f, 24.0f,  6.0f)
        },

        // -----------------------------------------
        // 外側の建物列
        // 大きく左右へ旋回するためのルート
        // -----------------------------------------

        BuildingDefinition
        {
            DirectX::XMFLOAT3(-38.0f, 5.5f, -65.0f),
            DirectX::XMFLOAT3(5.0f, 5.5f, 6.0f)
        },
        BuildingDefinition
        {
            DirectX::XMFLOAT3(38.0f, 7.0f, -65.0f),
            DirectX::XMFLOAT3(5.0f, 7.0f, 6.0f)
        },

        BuildingDefinition
        {
            DirectX::XMFLOAT3(-38.0f, 20.0f, -35.0f),
            DirectX::XMFLOAT3(7.0f, 20.0f,   7.0f)
        },
        BuildingDefinition
        {
            DirectX::XMFLOAT3(38.0f, 5.0f, -35.0f),
            DirectX::XMFLOAT3(5.0f, 5.0f, 6.0f)
        },

        BuildingDefinition
        {
            DirectX::XMFLOAT3(-38.0f, 6.0f, -5.0f),
            DirectX::XMFLOAT3(5.0f, 6.0f, 6.0f)
        },
        BuildingDefinition
        {
            DirectX::XMFLOAT3(38.0f, 4.5f, -5.0f),
            DirectX::XMFLOAT3(5.0f, 4.5f, 6.0f)
        },

        BuildingDefinition
        {
            DirectX::XMFLOAT3(-38.0f, 24.0f, 25.0f),
            DirectX::XMFLOAT3(7.0f, 24.0f,  7.0f)
        },
        BuildingDefinition
        {
            DirectX::XMFLOAT3(38.0f, 7.0f, 25.0f),
            DirectX::XMFLOAT3(5.0f, 7.0f, 6.0f)
        },

        BuildingDefinition
        {
            DirectX::XMFLOAT3(-38.0f, 4.0f, 55.0f),
            DirectX::XMFLOAT3(5.0f, 4.0f, 6.0f)
        },
        BuildingDefinition
        {
            DirectX::XMFLOAT3(38.0f, 25.0f, 55.0f),
            DirectX::XMFLOAT3(7.0f, 25.0f,  7.0f)
        },

        BuildingDefinition
        {
            DirectX::XMFLOAT3(-38.0f, 26.0f, 85.0f),
            DirectX::XMFLOAT3(7.0f, 26.0f,  7.0f)
        },
        BuildingDefinition
        {
            DirectX::XMFLOAT3(38.0f, 4.5f, 85.0f),
            DirectX::XMFLOAT3(5.0f, 4.5f, 6.0f)
        }
    };

    for (const BuildingDefinition& definition :
        buildingDefinitions)
    {
        if (!AddBuilding(
            definition.center,
            definition.halfExtents))
        {
            return false;
        }
    }

    if(m_mode==RunMode::TimeAttack) {
        const DirectX::XMFLOAT4 goalColor{.29f,.94f,.78f,1};
        for(float x : {-goalHalfWidth,goalHalfWidth}) {
            if(!AddGameObject(std::make_unique<ColoredBoxObject>(DirectX::XMFLOAT3{x,goalHeight*.5f,goalZ},
                DirectX::XMFLOAT3{.32f,goalHeight,.32f},goalColor))) return false;
        }
        if(!AddGameObject(std::make_unique<ColoredBoxObject>(DirectX::XMFLOAT3{0,goalHeight,goalZ},
            DirectX::XMFLOAT3{goalHalfWidth*2.f+.32f,.32f,.32f},goalColor))) return false;
    }
    auto city=std::make_unique<TrainingCityObject>(GetPhysicsWorld());
    m_city=city.get();
    if(!AddGameObject(std::move(city))) { m_city=nullptr;return false; }

    return true;
}

bool WirePlaygroundScene::AddBuilding(
    const DirectX::XMFLOAT3& center,
    const DirectX::XMFLOAT3& halfExtents)
{
    if (halfExtents.x <= 0.0f ||
        halfExtents.y <= 0.0f ||
        halfExtents.z <= 0.0f)
    {
        return false;
    }

    Building building;

    building.bounds =
    {
        DirectX::XMFLOAT3(
            center.x - halfExtents.x,
            center.y - halfExtents.y,
            center.z - halfExtents.z),

        DirectX::XMFLOAT3(
            center.x + halfExtents.x,
            center.y + halfExtents.y,
            center.z + halfExtents.z)
    };

    const CollisionMask buildingMask =
        ToCollisionMask(
            CollisionLayer::World) |
        ToCollisionMask(
            CollisionLayer::WireAnchor);

    building.colliderId =
        GetPhysicsWorld().AddBox(
            building.bounds,
            buildingMask);

    if (building.colliderId ==
        InvalidColliderId)
    {
        LOG_ERROR(
            "Failed to create playground building.");

        return false;
    }

    // -----------------------------------------
    // 建物の表示
    // -----------------------------------------

    const float buildingHeight =
        halfExtents.y *
        2.0f;

    const float heightRatio =
        std::clamp(
            (buildingHeight - 10.0f) /
            42.0f,
            0.0f,
            1.0f);

    // 低い建物は茶色寄り、
    // 高い建物は青灰色寄りにする
    const DirectX::XMFLOAT4 buildingColor
    {
        0.42f -
            heightRatio *
            0.12f,

        0.32f +
            heightRatio *
            0.08f,

        0.25f +
            heightRatio *
            0.18f,

        1.0f
    };

    const DirectX::XMFLOAT3 buildingSize
    {
        halfExtents.x *
            2.0f,

        halfExtents.y *
            2.0f,

        halfExtents.z *
            2.0f
    };

    auto buildingVisual =
        std::make_unique<ColoredBoxObject>(
            center,
            buildingSize,
            buildingColor);

    if (!AddGameObject(
        std::move(buildingVisual)))
    {
        GetPhysicsWorld().RemoveCollider(
            building.colliderId);

        LOG_ERROR(
            "Failed to create building visual.");

        return false;
    }

    m_buildings.push_back(
        building);

    return true;
}
