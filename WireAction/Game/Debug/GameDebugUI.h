#pragma once
namespace DirectX { struct XMFLOAT3; }
class Scene;
class SpeedBlurRenderer;
class WireActionController;
struct CameraModeSettings;

// 開発用の調整画面。
class GameDebugUI
{
public:
    static void Draw(Scene* scene, SpeedBlurRenderer& blur);
private:
    static void DrawWire(WireActionController& wire, const char* label, const DirectX::XMFLOAT3& playerPosition);
    static void DrawCameraMode(CameraModeSettings& settings, const char* label, bool showRoll);
};
