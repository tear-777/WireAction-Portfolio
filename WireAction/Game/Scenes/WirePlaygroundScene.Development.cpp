#include "WirePlaygroundScene.h"

#ifdef _DEBUG
#include "../Enemies/Enemy.h"
#include "../Objects/PhysicsObject.h"

#include "../../Engine/Input/Input.h"
#include <Windows.h>
#include <algorithm>
#include <cmath>

void WirePlaygroundScene::HandleDevelopmentShortcuts(const Input& input)
{
    if (m_harbor) {
        if (input.IsKeyPressed(VK_F5)) RespawnPlayer();
        return;
    }
    if (input.IsKeyPressed(VK_F4) || input.IsKeyPressed(VK_F5))
    {
        const auto savedSpawn = m_spawnPosition;
        if (m_harbor) {
        if (input.IsKeyPressed(VK_F5)) RespawnPlayer();
        return;
    }
    if (input.IsKeyPressed(VK_F4)) m_spawnPosition = {0, 2, 135};
        RespawnPlayer();
        m_spawnPosition = savedSpawn;
    }
    if (input.IsKeyPressed(VK_F2)) TravelToDistrict((m_cityDistrict+1)%4);
    if (input.IsKeyPressed(VK_F8)) ResetSwingCourse(false);
    if (input.IsKeyPressed(VK_F9)) ResetSwingCourse(true);
    if (input.IsKeyPressed(VK_F6) && m_trainingEnemy)
        m_trainingEnemy->SetEnabled(m_trainingEnemy->GetColliderId() == InvalidColliderId);
    if (input.IsKeyPressed(VK_F7) && m_trainingEnemy)
        m_trainingEnemy->Respawn();

    // F3キーでグリッドとCollider線を切り替える
    if (input.IsKeyPressed(
        VK_F3))
    {
        m_showStageGuides =
            !m_showStageGuides;
    }
}

void WirePlaygroundScene::StartPillarRun()
{
    const auto saved=m_spawnPosition;
    m_spawnPosition={552,12,568};
    RespawnPlayer();
    m_spawnPosition=saved;
    m_dualWireController.SetSwingPrototype(true);
    m_cameraController.Reset(90,0);
    if (m_player) m_player->GetRigidbody().SetVelocity(0,0,24);
}

void WirePlaygroundScene::StartCornerRun(bool trial)
{
    const auto saved = m_spawnPosition;
    m_spawnPosition = {220,12,-68};
    RespawnPlayer();
    m_spawnPosition = saved;
    m_dualWireController.SetSwingPrototype(trial);
    m_cornerMode = trial ? 1 : 0;
    m_cornerRuns[m_cornerMode] = {};
    if (m_player) m_player->GetRigidbody().SetVelocity(0,0,24);
}

void WirePlaygroundScene::RecordCornerFrame()
{
    if (m_cornerMode < 0 || !m_player) return;
    if (m_dualWireController.IsSwingPrototype() != (m_cornerMode == 1) || m_combatController.IsLocked()) {
        m_cornerMode = -1;
        return;
    }
    auto& run = m_cornerRuns[m_cornerMode];
    const auto& velocity = m_player->GetRigidbody().GetVelocity();
    const float speed = std::hypot(std::hypot(velocity.x,velocity.z),velocity.y);
    const float height = m_player->GetPosition().y;
    const auto left = m_dualWireController.GetLeftWire().GetAttachmentRevision();
    const auto right = m_dualWireController.GetRightWire().GetAttachmentRevision();
    const bool attached = m_dualWireController.IsAnyAttached();
    if (run.attached) {
        auto& shot = run.lastThree[(run.shots-1)%3];
        shot.endSpeed = speed;
        shot.endHeight = height;
        shot.peakHeight = (std::max)(shot.peakHeight,height);
    }
    if (attached && (!run.attached || left != run.leftRevision || right != run.rightRevision)) {
        run.lastThree[run.shots%3] = {speed,speed,height,height,height};
        ++run.shots;
    }
    run.attached = attached;
    run.leftRevision = left;
    run.rightRevision = right;
}

void WirePlaygroundScene::ResetSwingCourse(bool airborne)
{
    const auto saved=m_spawnPosition;
    m_spawnPosition={220,airborne?18.f:2.f,-80};
    RespawnPlayer();
    m_spawnPosition=saved;
    if(airborne && m_player)m_player->GetRigidbody().SetVelocity(0,0,18);
}

void WirePlaygroundScene::ResetBridgeCourse(int startMode)
{
    startMode=std::clamp(startMode,0,3);
    constexpr float heights[]={2.f,18.f,32.f,45.f};
    const auto saved=m_spawnPosition;
    m_spawnPosition={220,heights[startMode],110};
    RespawnPlayer();
    m_spawnPosition=saved;
    m_dualWireController.SetSwingPrototype(true);
    m_dualWireController.SetBridgeCourseActive(true);
    if(startMode>0 && m_player)m_player->GetRigidbody().SetVelocity(0,0,30);
}

void WirePlaygroundScene::TravelToDistrict(int district)
{
    constexpr DirectX::XMFLOAT3 starts[]={{-315,2,-315},{360,2,360},{0,2,-360},{-315,2,195}};
    const int next=std::clamp(district,0,3);

    m_cityDistrict=next;
    // Respawning after a fall stays in the selected district.
    m_spawnPosition=starts[next];
    RespawnPlayer();
}

#endif
