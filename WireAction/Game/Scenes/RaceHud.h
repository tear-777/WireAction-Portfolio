#pragma once

#include <DirectXMath.h>

class Camera;
class HarborMinimap;
class RaceCountdown;
enum class RunMode;
struct RunProgress;
namespace HarborIsland { struct Gate; }

// One frame's HUD. The status panel sets the minimap position before the
// scene is updated; the course overlay uses the updated camera after the blur pass.
class RaceHud
{
public:
    struct StatusInput
    {
        bool endRequested;
        bool hovered;
    };

    struct Checkpoint
    {
        const HarborIsland::Gate& gate;
        unsigned number;
        bool isFinish;
        DirectX::XMFLOAT3 playerPosition;
        float playerHeight;
        float heading;
    };

    StatusInput DrawStatus(RunMode mode, int stage, const RunProgress& run, bool resultLoadFailed);
    void DrawCheckpoint(const Checkpoint& point, const Camera& camera, const HarborMinimap& minimap) const;
    static void DrawCountdown(const RaceCountdown& countdown);

private:
    float m_mapLeft = 0.f;
    float m_mapTop = 0.f;
};
