#pragma once
#include "../RunProgress.h"
#include "../GameAudio.h"
#include "../Stage/HarborIsland.h"
#include "../Stage/PortDayCycle.h"
#include "HarborMinimap.h"
#include "../../Engine/Graphics/Mesh.h"
#include "../../Engine/Graphics/SpeedBlurRenderer.h"
#include "../../Engine/Graphics/PlayerShadowRenderer.h"
#include "../../Engine/Graphics/WireRenderer.h"
#include "../../Engine/Graphics/CombatPresentation.h"
#include "../../Engine/Graphics/SkyBoxRenderer.h"

#include <DirectXMath.h>

#include <vector>
#include <memory>

#include "../../Engine/Graphics/ThirdPersonCameraController.h"
#include "../../Engine/Physics/PhysicsWorld.h"
#include "../../Engine/Physics/PhysicsMovementSolver.h"
#include "../../Engine/Scene/Scene.h"

#include "../Player/GasBoostController.h"
#include "../Player/PlayerController.h"
#include "../Player/PlayerOrientationController.h"
#include "../Player/DualWireActionController.h"
#include "../Player/WireAirControlController.h"
#include "../Player/WallImpactController.h"
#include "../Player/CombatController.h"
#include "../Player/GasParticleSystem.h"
#include "../Player/TraversalWireVisuals.h"
#include "../Player/FlightSpeedEffects.h"
#include "../Player/FlightWindProximity.h"

class GameTuning;
class RaceHud;
class PhysicsObject;
class Enemy;
class TrainingCityObject;

/**
 * @brief ワイヤーアクションのデモプレイ用Sceneです。
 *
 * 複数の建物を配置し、ワイヤー移動、ガスブースト、
 * 地上移動、ジャンプ、衝突判定を確認します。
 */
class WirePlaygroundScene final :
    public Scene
{
public:
    explicit WirePlaygroundScene(GameAudio& audio, RunMode mode = RunMode::FreeRun,int stage=1);
    ~WirePlaygroundScene() override;
#ifdef _DEBUG
    static std::unique_ptr<WirePlaygroundScene> CreateTraining(GameAudio& audio);
#endif
    bool IsTrainingTargetDefeated() const;
    RunMode GetRunMode() const { return m_mode; }
    int StageNumber() const {return m_stageNumber;}
    size_t NextCheckpoint() const {return m_nextCheckpoint;}
    void DrawCourseTarget(const RaceHud& hud) const;
    bool ReachedTimeGoal() const { return m_reachedGoal; }
    void DrawTargetMarkers();
    float GetPlayerSpeed() const;
    DirectX::XMFLOAT3 GetFlightVelocityInView() const;
    bool ShowsFlightWind() const { return m_showFlightWind; }
    float FlightWindBoost() const { return m_speedEffects.WindBoost(); }
    DirectX::XMFLOAT4 FlightWindEdges() const { return m_windProximity.Edges(); }
    const SpeedBlurSettings& GetSpeedBlurSettings() const { return m_speedBlurSettings; }
protected:
    void OnDrawBackground() override;
    void OnDrawEffects() override;
    bool OnInitialize() override;

    void OnUpdate(
        float deltaSeconds,
        const Input& input) override;

    /**
     * @brief Rigidbodyの物理積分前に呼ばれます。
     */
    void OnPrePhysicsUpdate(
        float fixedDeltaSeconds) override;

    /**
     * @brief Rigidbodyの物理積分後に呼ばれます。
     */
    void OnPostPhysicsUpdate(
        float fixedDeltaSeconds) override;

    void OnShutdown() override;

private:
    std::unique_ptr<GameTuning> m_tuning;
    GameAudio& m_audio;
    float m_wireShotVolume = .426f, m_wireTensionVolume = .451f;
    float m_swingJumpVolume = .35f;
    float m_flightWindVolume = .23f, m_fastWindVolume = .08f;
    float m_windStartSpeed = 14.f, m_windFadeSeconds = .35f;
    float m_flightWindStrength = 0.f;
    void UpdateFlightWindAudio(float airspeed, float dt);
    FlightSpeedSettings m_speedSettings;
    FlightSpeedEffects m_speedEffects;
    FlightWindProximitySettings m_windProximitySettings;
    FlightWindProximity m_windProximity;
    enum class TensionCue { Idle, WaitingForLoad, WaitingForPose };
    TensionCue m_tensionCue = TensionCue::Idle;
    void UpdateWireTension(const WireLoadFrame& wire, float dt);
    void PresentWireTension(WirePullSource source);
    RunMode m_mode=RunMode::FreeRun;
    bool m_harbor=true;
    bool UsesPortIsland() const { return m_harbor && m_mode == RunMode::FreeRun; }
    int m_stageNumber=1;
    size_t m_nextCheckpoint=0;
    float m_spawnHeading=0;
    Mesh m_bridgeLights, m_pairedPierLights, m_airArcLights, m_terraceLights, m_ascentRoofTrim;
    HarborMinimap m_minimap;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_courseLightShader;
    bool CreateCourseLights();
    void DrawCourseLights() const;
    void RecoverFromWater();
    bool m_reachedGoal=false;
    static constexpr float goalZ=80.f, goalHalfWidth=9.f, goalHeight=26.f;
    bool CreateTrainingCourses();
    bool CreateCityStage();
    void ConfigurePlayerAndCamera();
    SkyBoxRenderer m_skyBoxRenderer;
    PortDayCycle m_dayCycle;
    PlayerShadowRenderer m_playerShadow;
    void DrawPlayerShadow();
    bool m_showFlightWind = true;
    bool m_cityFogEnabled = true;
    float m_cityFogStrength = 0.24f;
    float m_cityFogStart = 100.0f;
    float GetFogProtectedRadius() const;
    SpeedBlurSettings m_speedBlurSettings;
    GasParticleSystem m_gasParticles;
    ParticleRenderer m_particleRenderer;
    WireRenderer m_wireRenderer;
    TraversalWireVisuals m_traversalWireVisuals;
    CombatPresentation m_combatPresentation;
    float m_gasPulseRemaining=0, m_previousGasVerticalSpeed=0;
    CombatController m_combatController;
    float m_lastAppliedDamage = 0;
    Enemy* m_trainingEnemy = nullptr;
    bool m_waitForWireRelease = false;
    Camera UpdateTraversalCamera(const Input& input, float deltaSeconds, const WireLoadFrame& load);
    float PlayerViewScale(const WireLoadFrame& load) const;
    bool IsWireTraversalActive() const;
    bool ShouldReserveWallJump() const;
    void UpdateTraversalInput(const Input& input, Camera gameplayCamera, float deltaSeconds);
    void UpdateGasParticles(float deltaSeconds);
    void UpdateCombatInput(const Input& input, const Camera& gameplayCamera);
    friend class GameDebugUI;
    friend class GameTuning;
#ifdef _DEBUG
    float m_debugLastImpactDot = 0.0f;
#endif
    /**
     * @brief デモ用の建物Colliderを追加します。
     */
    bool AddBuilding(
        const DirectX::XMFLOAT3& center,
        const DirectX::XMFLOAT3& halfExtents);

    /**
     * @brief プレイヤーを開始位置へ戻します。
     */
    void RespawnPlayer();
#ifdef _DEBUG
    void HandleDevelopmentShortcuts(const Input& input);
    struct ShotRecord {
        float startSpeed{}, endSpeed{}, startHeight{}, endHeight{}, peakHeight{};
    };
    struct CornerRun {
        unsigned shots{};
        bool attached{};
        std::uint64_t leftRevision{}, rightRevision{};
        ShotRecord lastThree[3]{};
    };
    CornerRun m_cornerRuns[2]{};
    int m_cornerMode = -1;
    void StartCornerRun(bool trial);
    void StartPillarRun();
    void RecordCornerFrame();
    void ResetSwingCourse(bool airborne);
    void ResetBridgeCourse(int startMode);
    void TravelToDistrict(int district);

    int m_cityDistrict = -1;
#endif
    TrainingCityObject* m_city=nullptr;
    bool m_showSwingColors=false;

    /**
     * @brief 床、建物、プレイヤー、ワイヤーをデバッグ描画します。
     */
    void AddDebugGeometry();

    /**
     * @brief 床グリッドや道路など、
     * デモステージの案内表示を追加します。
     */
    void AddStageGuideGeometry();

    // 床グリッドとCollider線を表示するか
    bool m_showStageGuides =
        true;

    /**
     * @brief デモステージ内の建物情報です。
     */
    struct Building
    {
        AxisAlignedBoundingBox bounds{};

        ColliderId colliderId =
            InvalidColliderId;
    };

    // -----------------------------------------
    // プレイヤー
    // -----------------------------------------

    PhysicsObject* m_player =
        nullptr;

    ColliderId m_playerColliderId =
        InvalidColliderId;

    DirectX::XMFLOAT3 m_spawnPosition
    {
        0.0f,
        2.0f,
        -75.0f
    };

    // この高さより落下したらリスポーン
    float m_respawnHeight =
        -15.0f;

    // -----------------------------------------
    // プレイヤー操作
    // -----------------------------------------

    PlayerController
        m_playerController;

    PlayerOrientationController
        m_playerOrientationController;

    GasBoostController
        m_gasBoostController;

    // 左右2本のワイヤーと仮想アンカーを統括
    DualWireActionController
        m_dualWireController;

    // ワイヤー接続中の空中操舵
    WireAirControlController
        m_wireAirControlController;

    // 三人称カメラ
    ThirdPersonCameraController
        m_cameraController;
    static constexpr float MaxPlayerViewScale = 2.6f;
    struct {
        float ground = 1.65f;
        float flight = 2.05f;
        float bridge = 2.4f;
        float pillar = 1.15f;
    } m_playerViewScale;

    // -----------------------------------------
    // 物理更新状態
    // -----------------------------------------

    DirectX::XMFLOAT3
        m_previousPhysicsPosition
    {
        0.0f,
        0.0f,
        0.0f
    };

    AxisAlignedBoundingBox
        m_previousPhysicsBounds{};

    bool m_hasPreviousPhysicsState =
        false;


    // 空中ワイヤー移動中の壁衝突。接触開始時だけ速度保持率を適用する。
    WallSlideSettings m_wallSlideSettings{};
    WallImpactController m_wallImpactController;

    // 壁接触を記憶する残り時間
    float m_wallContactGraceRemaining =
        0.0f;

    // 壁から離れた後も接触扱いにする時間
    float m_wallContactGraceDuration =
        0.15f;

    // 最後に接触した壁の外向き法線
    DirectX::XMFLOAT3 m_lastWallNormal
    {
        0.0f,
        0.0f,
        0.0f
    };

    // 壁から射出した直後の離脱アシスト残り時間
    float m_wallEscapeAssistRemaining =
        0.0f;

    // 壁離脱アシストを継続する時間
    float m_wallEscapeAssistDuration =
        0.35f;

    // 離脱対象となった壁の外向き法線
    DirectX::XMFLOAT3 m_wallEscapeNormal
    {
        0.0f,
        0.0f,
        0.0f
    };

    // -----------------------------------------
    // ステージ
    // -----------------------------------------

    AxisAlignedBoundingBox m_floorBounds
    {
        DirectX::XMFLOAT3(
            -600.0f,
            -1.0f,
            -600.0f),

        DirectX::XMFLOAT3(
            600.0f,
            0.0f,
            600.0f)
    };

    ColliderId m_floorColliderId =
        InvalidColliderId;

    std::vector<Building>
        m_buildings;
};
