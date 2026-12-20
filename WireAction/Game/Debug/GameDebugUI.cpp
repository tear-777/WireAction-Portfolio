#include "GameDebugUI.h"
#ifdef _DEBUG
#include "../../Engine/Graphics/SpeedBlurRenderer.h"
#include <cmath>
#include "../../Engine/Core/Application.h"

#include "../../Engine/Input/Input.h"
#include "../Stage/TrainingCityObject.h"
#include "../Settings/GameTuning.h"
#include "../../ThirdParty/imgui/imgui.h"
#include "../../Engine/Graphics/ImGuiBackend.h"
#include "../Objects/PhysicsObject.h"
#include "../Enemies/Enemy.h"
#include "../Scenes/WirePlaygroundScene.h"
#include <algorithm>

namespace
{
    enum class TuningPage { Movement, Swing, Camera, Input, Visual, Combat, Validation, Ranks };
    TuningPage tuningPage = TuningPage::Movement;

    void Edit(const char* label, float& value, float minimum, float maximum, float step = 0.05f)
    {
        ImGui::DragFloat(label, &value, step, minimum, maximum, "%.3f", ImGuiSliderFlags_AlwaysClamp);
    }

    void DrawFlightCue(const char* title, const char* riseLabel, FlightSpeedCue& cue)
    {
        ImGui::PushID(title);
        ImGui::Checkbox(title, &cue.enabled);
        ImGui::BeginDisabled(!cue.enabled);
        ImGui::SliderFloat("画角を広げる強さ", &cue.fovDegrees, 0.f, 8.f, "%.1f 度", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderFloat("画面端の風を強める量", &cue.windBoost, 0.f, .75f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderFloat(riseLabel, &cue.riseSeconds, .03f, 1.f, "%.3f 秒", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderFloat("余韻が消えるまで", &cue.fadeSeconds, .08f, 1.5f, "%.2f 秒", ImGuiSliderFlags_AlwaysClamp);
        ImGui::EndDisabled();
        ImGui::PopID();
    }

    void DrawFlightCamera(FlightCameraSettings& camera)
    {
        if (ImGui::TreeNode("水平高速飛行")) {
            auto& c = camera.cruise;
            ImGui::Checkbox("高速でカメラを引き、進行方向を先読みする", &c.enabled);
            ImGui::BeginDisabled(!c.enabled);
            Edit("開始する水平速度（m/s）", c.startSpeed, 5.f, 60.f, .5f);
            Edit("最大までの速度幅（m/s）", c.speedRange, 5.f, 60.f, .5f);
            ImGui::Text("水平速度 %.1f m/s で最大", c.startSpeed + c.speedRange);
            Edit("追加で引く距離（m）", c.pullback, 0.f, 2.5f);
            Edit("追加の先読み距離（m）", c.lookAhead, 0.f, 4.f);
            Edit("強まる時間（秒）", c.riseTime, .1f, 2.f, .01f);
            Edit("戻る時間（秒）", c.returnTime, .1f, 2.f, .01f);
            ImGui::TextWrapped("時間は変化の約9割が反映されるまで。急加速で既に引いている分は重ねません。");
            ImGui::EndDisabled();
            if (ImGui::Button("水平高速飛行を初期値に戻す")) c = {};
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("地面・水面すれすれの飛行")) {
            auto& s = camera.skim;
            ImGui::Checkbox("低空でカメラを下げて近づける", &s.enabled);
            ImGui::BeginDisabled(!s.enabled);
            Edit("開始する水平速度（m/s）", s.startSpeed, 5.f, 60.f, .5f);
            Edit("最大までの速度幅（m/s）", s.speedRange, 5.f, 60.f, .5f);
            Edit("効き始める足元の高さ（m）", s.height, 1.f, 15.f, .25f);
            ImGui::Text("水平速度 %.1f m/s 以上、足元 %.1f m 以下で最大", s.startSpeed + s.speedRange, s.height * .25f);
            Edit("近づく距離（m）", s.approach, 0.f, 1.5f, .05f);
            Edit("視点を下げる量（m）", s.drop, 0.f, .8f, .01f);
            Edit("水平に近づける角度（度）", s.levelDegrees, 0.f, 10.f, .1f);
            Edit("近づく時間（秒）", s.riseTime, .04f, 1.f, .01f);
            Edit("上昇時などに戻る時間（秒）", s.returnTime, .1f, 1.5f, .01f);
            ImGui::TextWrapped("地面・屋上・水面からの高さを使用します。時間は変化の約9割まで。橋スイング、柱旋回、急降下、手動操作を優先します。");
            ImGui::EndDisabled();
            if (ImGui::Button("低空飛行を初期値に戻す")) s = {};
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("地上からの初回離陸")) {
            auto& s = camera.takeoff;
            ImGui::Checkbox("踏ん張りから離陸までの緩急をつける", &s.enabled);
            ImGui::BeginDisabled(!s.enabled);
            Edit("踏ん張りで寄る距離（m）", s.approach, 0.f, .8f, .01f);
            Edit("踏ん張りで狭める角度（度）", s.narrowDegrees, 0.f, 7.f, .1f);
            Edit("寄る時間（秒）", s.braceTime, .06f, .5f, .01f);
            Edit("離陸で広げる強さ（度）", s.burstDegrees, 0.f, 10.f, .1f);
            Edit("画角が開く時間（秒）", s.openTime, .04f, .3f, .005f);
            Edit("飛び出しで引く距離（m）", s.pullback, 0.f, 2.f, .05f);
            Edit("引きが最大になる時間（秒）", s.lagTime, .06f, .45f, .01f);
            Edit("通常に戻る時間（秒）", s.returnTime, .12f, 1.5f, .01f);
            ImGui::TextWrapped("最後の一歩では距離を保ち、足が止まってから寄ります。画角と追従は離陸の合図で切り替わり、急加速の引きとは重ねません。");
            ImGui::EndDisabled();
            if (ImGui::Button("初期値に戻す")) s = {};
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("ビル街から広場・運河へ")) {
            auto& s = camera.street;
            ImGui::Checkbox("建物の間から抜けるときにカメラを引く", &s.enabled);
            ImGui::BeginDisabled(!s.enabled);
            Edit("開始する水平速度（m/s）", s.startSpeed, 5.f, 60.f, .5f);
            Edit("左右それぞれの検出距離（m）", s.sideRange, 5.f, 60.f, .5f);
            Edit("両側に建物が続く時間（秒）", s.entryTime, .1f, .8f, .01f);
            Edit("開けたことを確認する時間（秒）", s.openTime, .06f, .5f, .01f);
            Edit("建物の間で寄る距離（m）", s.approach, 0.f, 1.f, .05f);
            Edit("出口で引く距離（m）", s.pullback, 0.f, 2.5f, .05f);
            Edit("引きが最大になる時間（秒）", s.riseTime, .08f, .6f, .01f);
            Edit("通常に戻る時間（秒）", s.returnTime, .15f, 2.f, .01f);
            ImGui::TextWrapped("両側に建物が続いた後、片側でも奥まで開けたら反応します。短い隙間では引きません。水面すれすれでは低空の構図を優先します。");
            ImGui::EndDisabled();
            if (ImGui::Button("初期値に戻す")) s = {};
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("空中でワイヤーが張る直前")) {
            auto& s = camera.prePull;
            ImGui::Checkbox("通常の空中射出で画角を少し絞る", &s.enabled);
            ImGui::BeginDisabled(!s.enabled);
            Edit("狭める角度（度）", s.narrowDegrees, 0.f, 4.f, .1f);
            Edit("絞る時間（秒）", s.riseTime, .02f, .15f, .005f);
            Edit("絞りを戻す時間（秒）", s.returnTime, .025f, .2f, .005f);
            Edit("次に反応するまでの間隔（秒）", s.cooldown, .2f, 1.5f, .01f);
            ImGui::TextWrapped("腰を引く動きと巻き取り音で解除します。再射出の間隔が短いときや急降下・橋・柱では絞りません。張った後の広がりは既存の設定を使います。");
            ImGui::EndDisabled();
            if (ImGui::Button("初期値に戻す")) s = {};
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("高所の見下ろし")) {
            auto& h = camera.altitude;
            ImGui::Checkbox("高い所を飛ぶときに街を見下ろす", &h.enabled);
            ImGui::BeginDisabled(!h.enabled);
            Edit("開始する足元からの高さ（m）", h.startHeight, 5.f, 120.f, .5f);
            Edit("最大までの高さ幅（m）", h.heightRange, 5.f, 180.f, .5f);
            ImGui::Text("地面・屋根・水面から %.1f m で最大", h.startHeight + h.heightRange);
            Edit("見下ろし角の上限（度）", h.pitchDegrees, 0.f, 15.f, .1f);
            Edit("視界が開けてからの待ち時間（秒）", h.delay, 0.f, 1.f, .01f);
            Edit("強まる時間（秒）", h.riseTime, .1f, 2.f, .01f);
            Edit("戻る時間（秒）", h.returnTime, .1f, 2.f, .01f);
            ImGui::TextWrapped("短い屋根の隙間で反応する場合は待ち時間を増やしてください。急降下は専用のカメラを優先します。");
            ImGui::EndDisabled();
            if (ImGui::Button("高所の見下ろしを初期値に戻す")) h = {};
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("スイングの頂点")) {
            auto& a = camera.apex;
            ImGui::Checkbox("振り上がりの頂点で次の降下先を見せる", &a.enabled);
            ImGui::BeginDisabled(!a.enabled);
            Edit("必要な上昇速度（m/s）", a.minimumRise, 3.f, 30.f, .5f);
            Edit("頂点の何秒前から反応するか", a.leadSeconds, .1f, .6f, .01f);
            Edit("上昇に遅れてついていく距離（m）", a.lag, 0.f, .75f, .01f);
            Edit("見下ろし角の上限（度）", a.pitchDegrees, 0.f, 12.f, .1f);
            Edit("戻る時間（秒）", a.returnTime, .1f, 1.5f, .01f);
            ImGui::TextWrapped("一度下降してから振り上がったときに反応。頂点までの時間は上昇速度の変化から予測します。高所の見下ろしとは強い方を使います。");
            ImGui::EndDisabled();
            if (ImGui::Button("頂点の演出を初期値に戻す")) a = {};
            ImGui::TreePop();
        }
        if (ImGui::TreeNode("ワイヤーを離した瞬間")) {
            auto& r = camera.release;
            ImGui::Checkbox("解除・スイングジャンプのカメラ演出", &r.enabled);
            ImGui::BeginDisabled(!r.enabled);
            Edit("引き始める速度（m/s）", r.startSpeed, 0.f, 50.f, .5f);
            Edit("通常解除で引く距離（m）", r.pullback, 0.f, 2.f, .05f);
            Edit("ジャンプで引く距離（m）", r.jumpPullback, 0.f, 2.f, .05f);
            Edit("ジャンプで広げる画角（度）", r.jumpFovDegrees, 0.f, 10.f, .1f);
            Edit("最も離れるまでの時間（秒）", r.riseTime, .06f, .45f, .01f);
            Edit("追いつく時間（秒）", r.returnTime, .1f, 1.5f, .01f);
            ImGui::TextWrapped("ジャンプ時は通常解除と比べて大きい方の引きを使います。橋の下で先に押した場合は出口で発生し、再接続すると早めに戻ります。");
            ImGui::EndDisabled();
            if (ImGui::Button("離した瞬間の演出を初期値に戻す")) r = {};
            ImGui::TreePop();
        }
    }

    void EditRankLimit(const char* label, float& seconds, int minTicks, int maxTicks)
    {
        const float low=minTicks/100.f, high=maxTicks/100.f;
        float value=seconds;
        ImGui::BeginDisabled(minTicks==maxTicks);
        if (ImGui::DragFloat(label,&value,.1f,low,high,"%.2f 秒",ImGuiSliderFlags_AlwaysClamp) && std::isfinite(value))
            seconds=TimeAttackRanks::Ticks(std::clamp(value,low,high))/100.f;
        ImGui::EndDisabled();
        const int ticks=TimeAttackRanks::Ticks(seconds);
        ImGui::SameLine();
        ImGui::Text("%02d:%02d.%02d 以内",ticks/6000,ticks/100%60,ticks%100);
    }

    void DrawRanks(TimeAttackRanks& ranks)
    {
        ImGui::TextUnformatted("タイムアタックのランク基準（秒）");
        ImGui::TextWrapped("基準タイムと同じならそのランクを獲得します。Bを超えて完走するとCです。");
        ImGui::TextWrapped("「設定を保存」で次のリザルトとステージ選択に反映します。自己ベストのタイムは変わりません。");
        for (size_t i=0; i<ranks.stages.size(); ++i) {
            auto& limits=ranks.stages[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::Separator();
            ImGui::Text("ステージ %d",static_cast<int>(i)+1);
            ImGui::SameLine();
            if (ImGui::SmallButton("このステージを標準値に戻す")) limits=TimeAttackRanks::defaults[i];
            using Ranks=TimeAttackRanks;
            EditRankLimit("S",limits.s,Ranks::minTicks,Ranks::Ticks(limits.a)-1);
            EditRankLimit("A",limits.a,Ranks::Ticks(limits.s)+1,Ranks::Ticks(limits.b)-1);
            EditRankLimit("B",limits.b,Ranks::Ticks(limits.a)+1,Ranks::maxTicks);
            ImGui::PopID();
        }
    }
}

void GameDebugUI::DrawWire(WireActionController& wire, const char* label, const DirectX::XMFLOAT3& playerPosition)
{
    if (!ImGui::TreeNode(label)) return;
    ImGui::Text("接続中: %s", wire.IsAttached() ? "はい" : "いいえ");
    if (wire.IsAttached())
    {
        const auto& p = wire.GetAnchorPoint();
        const float distance = DirectX::XMVectorGetX(DirectX::XMVector3Length(
            DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&p), DirectX::XMLoadFloat3(&playerPosition))));
        ImGui::Text("実際の支点までの距離: %.2f", distance);
        ImGui::Text("実際の支点: %.2f  %.2f  %.2f", p.x, p.y, p.z);
        ImGui::Text("支点とプレイヤーの高低差: %.2f", p.y - playerPosition.y);
    }
    else ImGui::TextUnformatted("支点なし");
    if (wire.HasTargetCandidate())
    {
        const auto& p = wire.GetTargetCandidatePoint();
        ImGui::Text("接続候補: %.2f  %.2f  %.2f", p.x, p.y, p.z);
        ImGui::Text("候補とプレイヤーの高低差: %.2f", p.y - playerPosition.y);
    }
    else ImGui::TextUnformatted("接続候補なし");
    ImGui::Text("プレイヤー: %.2f  %.2f  %.2f", playerPosition.x, playerPosition.y, playerPosition.z);
    ImGui::TreePop();
}

void GameDebugUI::DrawCameraMode(CameraModeSettings& s, const char* label, bool showRoll)
{
    if (!ImGui::TreeNode(label)) return;
    Edit("カメラ距離", s.distance, 1, 30);
    Edit("高速時のカメラ距離", s.highSpeedDistance, 1, 30);
    Edit("視野角（度）", s.fieldOfView, 40, 100);
    Edit("注視点の高さ", s.targetHeight, 0, 4);
    Edit("高速時の注視点の高さ", s.highSpeedTargetHeight, 0, 4);
    Edit("進行方向を先読みする距離", s.lookAheadDistance, 0, 10);
    Edit("進行方向への自動回転速度", s.autoAlignmentSpeed, 0, 5);
    Edit("高速時の自動回転速度", s.highSpeedAutoAlignmentSpeed, 0, 8);
    Edit("追従速度", s.followSpeed, .1f, 30);
    Edit("上下の追従速度", s.verticalFollowSpeed, .1f, 30);
    if (showRoll) {
        ImGui::SliderAngle("最大傾き（度）", &s.maximumRoll, 0, 10, "%.1f 度", ImGuiSliderFlags_AlwaysClamp);
        Edit("傾きの追従速度", s.rollSpeed, .1f, 20);
    }
    ImGui::TreePop();
}

void GameDebugUI::Draw(Scene* scene, SpeedBlurRenderer& blur)
{
    if (!ImGuiBackend::IsDebugOverlayVisible()) return;
    bool visible = true;
    ImGui::SetNextWindowSize(ImVec2(620, 680), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_FirstUseEver);
    const bool expanded = ImGui::Begin("ワイヤーアクション調整", &visible);
    ImGui::PushItemWidth(150.0f);
    if (expanded)
    {
        ImGui::TextUnformatted("F1: 表示切替 ／ 調整後は「設定を保存」で次回へ引き継ぎ");
        ImGui::TextWrapped("数値をドラッグして調整。Ctrl＋クリックで直接入力できます。ウィンドウの外ではゲーム操作が有効です。");
        auto* s = dynamic_cast<WirePlaygroundScene*>(scene);
        if (!s || !s->m_player)
        {
            ImGui::TextUnformatted("調整対象のプレイヤーがいません。");
        }
        else
        {
            ImGui::Text("プレイヤー動作: %s", s->m_player->PlayerMotionName());
            auto& settings = s->m_tuning->values;
            auto& comparison = s->m_tuning->comparison;
            auto& comparisonReady = s->m_tuning->comparisonReady;
            if(ImGui::Button("設定を保存")) settings.Save();
            ImGui::SameLine();
            if(ImGui::Button("保存した設定を読み込む") && settings.Load()) s->m_tuning->ranks.ResetInvalidStages();
            ImGui::SameLine();
            if(ImGui::Button("標準値に戻す")) settings.Defaults();
            ImGui::TextWrapped("%s",settings.status.c_str());
            ImGui::TextWrapped("保存先: %s",settings.path.u8string().c_str());
            if (ImGui::TreeNode("調整値のA・B比較")) {
                ImGui::TextWrapped("全カテゴリの保存対象を一時記録。位置・速度・新旧移動モードは対象外。再起動やシーン作り直しで記録は消えます。");
                for (int i=0;i<2;++i) {
                    ImGui::PushID(i);
                    ImGui::TextUnformatted(i==0 ? "A" : "B"); ImGui::SameLine();
                    if (ImGui::Button("現在値を記録")) {
                        comparison[i]=settings.Capture(); comparisonReady[i]=true;
                        settings.status=i==0 ? "Aに記録しました。" : "Bに記録しました。";
                    }
                    ImGui::SameLine();
                    ImGui::BeginDisabled(!comparisonReady[i]);
                    if (ImGui::Button("適用") && !settings.Apply(comparison[i]))
                        settings.status="比較値を適用できませんでした。現在値は維持します。";
                    ImGui::EndDisabled();
                    ImGui::SameLine(); ImGui::TextUnformatted(comparisonReady[i] ? "記録あり" : "未記録");
                    ImGui::PopID();
                }
                ImGui::TextWrapped("Aを記録 → 調整してBを記録 → A/Bを適用し、同じ試走開始位置で比較してください。適用は即時なので停止中がおすすめです。");
                ImGui::TreePop();
            }
            if (ImGui::BeginTabBar("調整カテゴリ", ImGuiTabBarFlags_FittingPolicyScroll)) {
                const char* labels[]={"通常移動","橋・柱","カメラ","操作","見た目・音","戦闘","検証","ランク"};
                for (int i=0;i<IM_ARRAYSIZE(labels);++i) {
                    if (ImGui::BeginTabItem(labels[i])) {
                        tuningPage=static_cast<TuningPage>(i);
                        ImGui::EndTabItem();
                    }
                }
                ImGui::EndTabBar();
            }
            ImGui::BeginChild("調整項目", ImVec2(0,0), false);
            if (tuningPage == TuningPage::Ranks) DrawRanks(s->m_tuning->ranks);
            if (tuningPage == TuningPage::Input) {
                if (ImGui::CollapsingHeader("コントローラー操作"))
                {
                    ImGui::TextWrapped("左スティック：移動／飛行操舵　右スティック：視点　RT：ワイヤー（保持）　LT＋左スティック左右：支点旋回　A：ジャンプ／壁蹴り　X：攻撃　Y：ロック切替");
                    ImGui::TextWrapped("通常飛行では、張った後に左スティックを左右へ深く倒し続けると、その側のワイヤーを支点に旋回します。");
                    ImGui::TextWrapped("LB：ブースト　十字キー左：巻き取り／敵へ近づく　RB：延長／敵から離れる　十字キー上下：部位切替。再接続やウィンドウ復帰後は一度すべてのボタン・スティックを離してください。操作欄で右スティック速度を調整・保存できます。");
                }
                bool fullscreen = Application::IsFullscreen();
                if (ImGui::Checkbox("全画面（F11 / Alt+Enter）", &fullscreen)) Application::SetFullscreen(fullscreen);
                ImGui::Checkbox("次回は全画面で起動", &Application::startFullscreen);
            }
            ImGui::Separator();
            if(s->m_city && !s->m_harbor && tuningPage == TuningPage::Validation && ImGui::CollapsingHeader("拡張マップ・負荷確認",ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::TextUnformatted("試走マップ / F2で区画を順番に移動");
                const char* names[]={"低層住宅街","高層街","並木通り","橋の公園"};
                for(int i=0;i<4;++i) { if(i%2)ImGui::SameLine();if(ImGui::Button(names[i]))s->TravelToDistrict(i); }

                ImGui::SliderFloat("街の描画距離",&s->m_city->drawDistance,240.f,750.f);
                ImGui::SliderFloat("窓などの詳細表示距離",&s->m_city->detailDistance,60.f,220.f);
                ImGui::Text("%.1f FPS / %.2f ms",ImGui::GetIO().Framerate,1000.f/(std::max)(1.f,ImGui::GetIO().Framerate));
                ImGui::Text("街の描画: %u区画 / 全%u区画 / %u回",s->m_city->visibleChunks,s->m_city->ChunkCount(),s->m_city->drawCalls);
                ImGui::Text("街の描画CPU: %.3f ms（GPU時間は含まない）",s->m_city->drawCpuMs);
                const auto& stats=s->GetPhysicsWorld().GetQueryStats();
                ImGui::Text("AABB候補率: %.1f%%（起動後累計）",stats.exhaustiveCandidates?100.0*stats.candidates/stats.exhaustiveCandidates:0.0);
                ImGui::TextWrapped("木は幹に接続可能。葉・窓は表示専用。配置データと当たり判定を分け、後からモデルへ差し替える構成です。");
            }
            if (tuningPage == TuningPage::Visual && ImGui::CollapsingHeader("ワイヤー・飛行音")) {
                ImGui::SliderFloat("橋スイング・柱旋回の射出音量", &s->m_wireShotVolume, 0.f, 1.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderFloat("張り音量", &s->m_wireTensionVolume, 0.f, 1.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderFloat("スイングジャンプの風切り音量", &s->m_swingJumpVolume, 0.f, 1.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderFloat("通常の風量（風が吹く1）", &s->m_flightWindVolume, 0.f, 1.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderFloat("高速で重ねる風量（風が吹く2）", &s->m_fastWindVolume, 0.f, 1.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderFloat("風音が出始める速度", &s->m_windStartSpeed, 0.f, 50.f, "%.1f m/s", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderFloat("減速時の風音の余韻", &s->m_windFadeSeconds, .05f, 1.5f, "%.2f 秒", ImGuiSliderFlags_AlwaysClamp);
            }
            if (tuningPage == TuningPage::Visual)
                ImGui::Checkbox("飛行中の風の筋", &s->m_showFlightWind);
            if (tuningPage == TuningPage::Visual && ImGui::CollapsingHeader("ワイヤーの加速演出")) {
                auto& settings = s->m_speedSettings;
                DrawFlightCue("ワイヤーが張った瞬間", "張ってから最大になるまで", settings.tension);
                auto& response = settings.response;
                ImGui::BeginDisabled(!settings.tension.enabled);
                ImGui::Checkbox("通常飛行の引きの強さに合わせる", &response.enabled);
                ImGui::BeginDisabled(!response.enabled);
                constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;
                ImGui::SliderFloat("弱い張り直しの倍率", &response.minimum, 0.f, 1.f, "%.2f 倍", flags);
                ImGui::SliderFloat("最大になる加速度", &response.fullAcceleration, 5.f, 100.f, "%.1f m/s²", flags);
                ImGui::SliderFloat("最大になる進路の変化", &response.fullTurnRate, 15.f, 240.f, "%.0f 度/秒", flags);
                ImGui::SliderFloat("最大になる落下速度", &response.fullDescent, 5.f, 60.f, "%.1f m/s", flags);
                ImGui::Text("直前の張りの強さ　%.0f%%", s->m_speedEffects.LastTensionStrength() * 100.f);
                ImGui::TextWrapped("3つのうち最も強い反応を画角と風の筋に使います。地上離陸・橋・柱は従来の強さです。");
                ImGui::EndDisabled();
                ImGui::EndDisabled();
                ImGui::Separator();
                DrawFlightCue("スイングの底", "底を抜けてから最大になるまで", settings.bottom);
                ImGui::BeginDisabled(!settings.bottom.enabled);
                ImGui::SliderFloat("下降中に強める時間", &settings.descentSeconds, .05f, 1.5f, "%.2f 秒", ImGuiSliderFlags_AlwaysClamp);
                ImGui::EndDisabled();
                ImGui::TextWrapped("底の演出は通常移動と橋で、下降から上昇に変わる瞬間が目安です。重なったときは強い方を使います。");
                ImGui::TextWrapped("画角はカメラの速度連動画角と視野角の上限に従います。風の筋を切ると画角だけで比較できます。");
                if (ImGui::Button("加速演出を初期値に戻す")) settings = {};
            }
            if (tuningPage == TuningPage::Visual && ImGui::CollapsingHeader("地形に合わせた風")) {
                auto& wind = s->m_windProximitySettings;
                ImGui::Checkbox("地形に合わせて風の筋と橋の通過音を変える", &wind.enabled);
                ImGui::BeginDisabled(!wind.enabled);
                ImGui::TextWrapped("近い側の画面端だけ風が強まります。高所では周囲が開けると風の筋が薄くなります。");
                constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;
                ImGui::SliderFloat("壁に反応する距離", &wind.sideDistance, 2.f, 40.f, "%.1f m", flags);
                ImGui::SliderFloat("左右の風の強さ", &wind.sideGain, 0.f, 2.f, "%.2f", flags);
                ImGui::SliderFloat("地面・水面に反応する高さ", &wind.groundDistance, 1.f, 30.f, "%.1f m", flags);
                ImGui::SliderFloat("画面下の風の強さ", &wind.groundGain, 0.f, 2.f, "%.2f", flags);
                ImGui::SliderFloat("橋桁・天井に反応する距離", &wind.overheadDistance, 2.f, 60.f, "%.1f m", flags);
                ImGui::SliderFloat("画面上の風の強さ", &wind.overheadGain, 0.f, 2.f, "%.2f", flags);
                ImGui::SliderFloat("高所の風が最も薄くなる高さ", &wind.openHeight, 10.f, 120.f, "%.0f m", flags);
                ImGui::SliderFloat("高所で風の筋を弱める割合", &wind.openReduction, 0.f, 1.f, "%.2f", flags);
                ImGui::SliderFloat("通り過ぎた後の風の余韻", &wind.fadeSeconds, .03f, .6f, "%.2f 秒", flags);
                ImGui::SliderFloat("橋の通過音（高速の風に加算）", &wind.bridgeSoundGain, 0.f, 2.f, "%.2f 倍", flags);
                ImGui::EndDisabled();
                if (ImGui::Button("地形に合わせた風を初期値に戻す")) wind = {};
            }
            if (tuningPage == TuningPage::Visual && ImGui::CollapsingHeader("遠景フォグ")) {
                ImGui::Checkbox("遠景フォグを使う", &s->m_cityFogEnabled);
                ImGui::SliderFloat("遠景の濃さ", &s->m_cityFogStrength, 0.f, 1.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                const float reach = s->GetFogProtectedRadius();
                ImGui::SliderFloat("かかり始める距離", &s->m_cityFogStart, reach, 900.f, "%.0f m", ImGuiSliderFlags_AlwaysClamp);
                ImGui::Text("プレイヤーから %.0f m 以内はワイヤーの射程として鮮明に保ちます。", reach);
            }
            if (tuningPage == TuningPage::Visual && ImGui::CollapsingHeader("速度ブラー")) {
                auto& v = s->m_speedBlurSettings;
                ImGui::Checkbox("速度ブラーを使う", &v.enabled);
                ImGui::Checkbox("前方にも放射状ブラーをかける", &v.frontBlur);
                Edit("左右端のブラー：鮮明に保つ画面幅の割合",v.clearWidth,0.f,1.f);
                Edit("左右端のブラー：境界のなだらかさ",v.edgeFade,.02f,1.f);
                Edit("曲がる先の鮮明な範囲を広げる量",v.directionBias,0.f,.5f);
                Edit("最大強度", v.maxStrength, 0.f, .7f);
                Edit("開始速度", v.startSpeed, 0.f, 140.f);
                Edit("最大強度になる速度", v.maxSpeed, v.startSpeed + 1.f, 200.f);
                v.maxSpeed = (std::max)(v.maxSpeed,v.startSpeed+1.f);
                if(v.frontBlur) Edit("前方ブラー：中央を鮮明に保つ半径", v.centerRadius, 0.f, .9f);
                Edit("速度変化への反応", v.responseSpeed, 1.f, 45.f);
                int samples=static_cast<int>(std::lround(v.sampleCount));
                if(ImGui::SliderInt("サンプル数",&samples,2,32)) v.sampleCount=static_cast<float>(samples);
                ImGui::Text("現在の速度 %.1f ／ ブラー強度 %.3f",blur.GetCurrentSpeed(),blur.GetCurrentStrength());
                if (ImGui::Button("ブラーを初期値に戻す")) v = SpeedBlurSettings{};
            }

            if(tuningPage == TuningPage::Visual) ImGui::Checkbox("主支点を色分け（黄：主支点／青：補助）",&s->m_showSwingColors);
            if(tuningPage == TuningPage::Visual && ImGui::CollapsingHeader("腰のガスエフェクト"))
            {
                auto& gas=s->m_gasParticles;
                ImGui::Checkbox("ガスの煙を表示",&gas.m_enabled);
                Edit("発生量（片側・毎秒）",gas.m_rate,20.f,200.f,1.f);
                Edit("煙の寿命（秒）",gas.m_lifetime,.1f,.6f,.01f);
                Edit("煙の太さ",gas.m_size,.05f,.6f,.01f);
                Edit("煙の濃さ",gas.m_opacity,.05f,.85f,.01f);
                Edit("左右の噴出口の間隔（片側）",gas.m_nozzleSpacing,.1f,1.f,.01f);
                Edit("噴出口の高さ補正",gas.m_nozzleHeight,-1.f,1.f,.01f);
                Edit("後方への噴射速度",gas.m_exhaustSpeed,2.f,16.f,.1f);
                ImGui::Text("表示中の粒子: %u / %u",static_cast<unsigned>(gas.GetParticles().size()),ParticleRenderer::Capacity);
                ImGui::TextWrapped("通常移動は細く、離陸は短く強く、Shift中は濃く噴射します。見た目だけの設定で、移動速度やガス消費量には影響しません。");
            }
            if (tuningPage == TuningPage::Combat && ImGui::CollapsingHeader("戦闘ワイヤー検証", ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::TextWrapped("F4: 検証エリアへ移動 ／ F5: 市街地の開始地点へ戻る ／ F6: 練習用の敵を表示・消去");
                ImGui::TextWrapped("敵の水色マーカーを向いてTabでロック（黄色）。ロックだけではワイヤーを出しません。左クリック長押しで周囲の地形に接続し、離陸・位置取りします。離すと解除。Tabでも解除できます。");
                ImGui::TextWrapped("A/D: 左右へ回り込み ／ W/S: 上下 ／ Q: 近づく ／ E: 離れる。右ドラッグは視点のみ。地形に接続できない間は慣性と重力で移動します。Fの攻撃時だけ敵へワイヤーを張ります。");
                ImGui::Text("ロック: %s ／ 接続: %s", s->m_combatController.IsLocked() ? "あり" : "なし",
                    s->m_combatController.IsAttached() ? "敵" : s->m_dualWireController.IsAnyAttached() ? "地形" : "なし");
                ImGui::Text("位置取りの目標距離: %.1f", s->m_combatController.GetLength());
                ImGui::TextWrapped("ロック中にホイール下で次の部位、上で前の部位：うなじ→左腕→右腕→左脚→右脚の順に循環。攻撃・離脱中は変更できません。うなじは背面から狙います。部位切断は未実装です。");
                ImGui::Text("選択部位: %s", s->m_combatController.IsLocked() ? Enemy::GetPartName(s->m_combatController.GetSelectedPart()) : "なし");
                ImGui::TextWrapped("ロック中にFで攻撃接近。未接続なら戦闘ワイヤーを自動射出します。旋回中からも接近へ切り替えられ、選択した部位へ向かいます。命中後はワイヤーを外して斬り抜けます。");
                ImGui::TextWrapped("判定は骨に追従する部位位置＋剣の届く範囲です。共通HPへのダメージ倍率：うなじ1.5倍、腕・脚0.35倍。部位ごとのHPや怯みは未実装です。");
                if(s->m_combatController.GetHitCount()>0)
                    ImGui::Text("直近の命中部位: %s",Enemy::GetPartName(s->m_combatController.GetLastHit().part));
                auto& combat = s->m_combatController;
                if(ImGui::TreeNode("攻撃結果の詳細・調整"))
                {
                    const auto& d=combat.GetAttackDebugInfo();
                    const char* endings[]={"記録なし","接近中","命中","通過して空振り","時間切れ","接地で中断",
                        "壁接触で中断","操作制限で中断／開始不可","対象消失・範囲外","解除で中断","未ロックで開始不可","距離・遮蔽により開始不可"};
                    ImGui::Text("今回の結果: %s",endings[static_cast<unsigned>(d.end)]);
                    if(d.end!=AttackDebugEnd::None && d.end!=AttackDebugEnd::NoLock)
                        ImGui::Text("攻撃時の選択部位: %s",Enemy::GetPartName(d.part));
                    if(d.hasSample)
                    {
                        ImGui::TextUnformatted(d.end==AttackDebugEnd::Hit ? "命中した時点の値" : "ここまでで部位に最も近づいた判定の値");
                        ImGui::Text("相対速度: %.2f ／ 部位倍率: %.2f",d.speed,d.partMultiplier);
                        if(d.angle>=0) ImGui::Text("進入角度: %.1f 度",d.angle);
                        else ImGui::TextUnformatted("進入角度: 計測不可（法線なし／相対移動なし）");
                        ImGui::Text("部位までの最短距離: %.2f ／ 判定半径: %.2f",d.distance,d.radius);
                        ImGui::Text("範囲内: %s ／ 表側: %s ／ 遮蔽なし: %s",d.inRange ? "はい":"いいえ",
                            d.exposed ? "はい":"いいえ",d.visible ? "はい":"いいえ");
                        if(!d.inRange)ImGui::TextUnformatted("届かない理由: 判定範囲の外");
                        if(!d.exposed)ImGui::TextUnformatted("当たらない理由: 部位の裏側");
                        if(!d.visible)ImGui::TextUnformatted("当たらない理由: 遮蔽または到達距離外");
                        ImGui::Text("%s: %.2f",d.end==AttackDebugEnd::Hit ? "計算ダメージ":"その速度で命中した場合の参考ダメージ",d.estimatedDamage);
                        if(d.end==AttackDebugEnd::Hit)ImGui::Text("実際のHP減少: %.2f",s->m_lastAppliedDamage);
                    }
                    else ImGui::TextUnformatted("移動経路の判定サンプルはまだありません。");
                    ImGui::TextWrapped("角度は部位の表面に正対して進むと0度、横切ると90度です。現在は記録のみで、威力や命中条件への角度補正はありません。表側判定は自機の位置で決まります。");
                    Edit("部位判定の半径倍率",combat.m_hitRadiusScale,.5f,2.f,.01f);
                    Edit("基礎ダメージ",combat.m_damageBase,0.f,100.f,1.f);
                    Edit("相対速度のダメージ係数",combat.m_damageSpeedFactor,0.f,5.f,.05f);
                    Edit("ダメージ計算に使う速度上限",combat.m_damageSpeedCap,1.f,100.f,1.f);
                    ImGui::TextWrapped("標準値: 半径1.0倍、基礎10、速度係数1.4、速度上限50。変更は次の判定から反映。記録値は書き換わりません。『設定を保存』で次回起動にも反映します。");
                    ImGui::TreePop();
                }
                ImGui::Checkbox("旋回ワイヤーを敵へ接続（OFFで周囲の地形）", &combat.m_enemyOrbitWire);
                Edit("戦闘旋回の最大距離", combat.m_positioningMaximumDistance, 30.f, 60.f, .5f);
                Edit("戦闘ワイヤーの張り替え間隔", s->m_dualWireController.m_combatReconnectInterval, .4f, 4.f, .05f);
                Edit("Q/Eで距離を変える速さ", combat.m_positioningDistanceSpeed, 3.f, 25.f, .5f);
                Edit("攻撃後の離脱時間（秒）", combat.m_exitDuration, .1f, 1.2f, .01f);
                Edit("自動旋回へ曲がる速さ（度／秒）", combat.m_orbitTurnDegrees, 10.f, 240.f, 1.f);
                Edit("A/D操作時に曲がる速さ（度／秒）", combat.m_manualOrbitTurnDegrees, 30.f, 360.f, 1.f);
                ImGui::TextWrapped("離脱時間を長くすると遠くまで通り抜けます。左クリックを押し続けると離脱後に再接続します。曲がる速さを下げると緩やかに旋回へ戻ります。通常旋回にも共通で効き、ワイヤーの張力による曲がりは別に働きます。");
                ImGui::TextWrapped("標準：離脱0.40秒、自動旋回42.97度/秒、A/D操作200.54度/秒。変更は即時反映されます。次回にも反映するには設定を保存してください。");
                const auto action = s->m_combatController.GetAction();
                const auto result = s->m_combatController.GetLastResult();
                ImGui::Text("行動: %s ／ 命中回数: %u", action == CombatAction::AttackApproach ? "攻撃接近" :
                    action == CombatAction::Exit ? "離脱" : action == CombatAction::Orbit ? "通常旋回" : "ロック待機",
                    s->m_combatController.GetHitCount());
                ImGui::Text("直近の攻撃: %s", result == CombatAttackResult::Hit ? "命中" :
                    result == CombatAttackResult::Miss ? "空振り" : result == CombatAttackResult::Interrupted ? "中断" : "未確定");
                if (s->m_trainingEnemy)
                {
                    auto& enemy=*s->m_trainingEnemy;
                    bool enabled=enemy.IsAnimationEnabled(), playing=enemy.IsAnimationPlaying();
                    if(ImGui::Checkbox("検証用モーションを有効化",&enabled))enemy.SetAnimationEnabled(enabled);
                    if(ImGui::Checkbox("アニメーション再生",&playing))enemy.SetAnimationPlaying(playing);
                    float speed=enemy.GetAnimationSpeed();
                    if(ImGui::SliderFloat("再生速度",&speed,.1f,2.f,"%.2f倍"))enemy.SetAnimationSpeed(speed);
                    if(ImGui::Button("モーションを先頭へ"))enemy.RestartAnimation();
                    ImGui::Text("再生位置: %.2f / %.2f 秒",enemy.GetAnimationTime(),enemy.GetAnimationDuration());
                    ImGui::TextWrapped("man内蔵の検証用モーションです。待機・歩行ではありません。水平移動は除去し、部位判定を骨に追従させています。無効化するとTポーズに戻ります。");
                    ImGui::Text("敵の体力: %.1f / %.0f ／ %s", s->m_trainingEnemy->GetHealth(),
                        s->m_trainingEnemy->GetMaximumHealth(), s->m_trainingEnemy->IsDefeated() ? "撃破済み" :
                        s->m_trainingEnemy->GetColliderId() == InvalidColliderId ? "非表示" : "生存");
                }
                const auto& hit = s->m_combatController.GetLastHit();
                if (hit.enemy != InvalidColliderId)
                {
                    ImGui::Text("最後の命中速度（部位との相対速度）: %.2f", hit.relativeSpeed);
                    ImGui::Text("計算ダメージ: %.1f ／ 実際の体力減少: %.1f", hit.damage, s->m_lastAppliedDamage);
                }
                ImGui::TextWrapped("F7: 敵を全回復して復活。ダメージは10＋相対速度×1.4、最大80の仮設定です。角度・部位倍率は未適用。");
            }
            if (tuningPage == TuningPage::Validation && ImGui::CollapsingHeader("プレイヤー", ImGuiTreeNodeFlags_DefaultOpen))
            {
                const auto p = s->m_player->GetPosition();
                const auto v = s->m_player->GetRigidbody().GetVelocity();
                const float speed = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMLoadFloat3(&v)));
                ImGui::Text("位置: %.2f  %.2f  %.2f", p.x, p.y, p.z);
                ImGui::Text("速度ベクトル: %.2f  %.2f  %.2f", v.x, v.y, v.z);
                ImGui::Text("速さ: %.2f   接地中: %s", speed, s->m_player->GetRigidbody().IsGrounded() ? "はい" : "いいえ");
            }
            if(tuningPage == TuningPage::Movement && ImGui::CollapsingHeader("通常移動：弧と加速",ImGuiTreeNodeFlags_DefaultOpen)) {
                ImGui::TextWrapped("水色の山括弧は直進、黄色の輪は柱の周回、紫のU字は橋のスイング。小さく薄い印は次の候補です。左クリック／RTで射出。");
                ImGui::Checkbox("通常移動：弧の切り返し補助",&s->m_dualWireController.m_normalArcEnabled);
                bool continuous=s->m_dualWireController.ContinuousTraversalEnabled();
                if(ImGui::Checkbox("比較：新しい通常移動（OFFで前回）",&continuous))
                    s->m_dualWireController.SetContinuousTraversal(continuous);
                ImGui::TextWrapped("切替時はワイヤーを解除し、速度は維持します。地上からの初回離陸・橋・柱・戦闘は共通。新方式は空中の次の射出から適用。比較モードは保存せず、起動時は新方式です。");
                Edit("下降からの振り上がり追加量",s->m_dualWireController.m_flowDiveGain,0.f,2.f,.05f);
                Edit("支点旋回に入るまでの横入力（秒）",s->m_dualWireController.m_attachedTurnHoldSeconds,.1f,1.5f,.01f);
                if(ImGui::TreeNode("高速落下からの振り上がり")) {
                    auto& w=s->m_dualWireController;
                    ImGui::Checkbox("高速落下の勢いを上昇へ活かす",&w.m_highDiveEnabled);
                    Edit("強化を始める下降速度",w.m_highDiveStart,15.f,60.f);
                    Edit("最大までの下降速度幅",w.m_highDiveRange,5.f,80.f);
                    Edit("通常弧の上向き速度の追加上限",w.m_highDiveExtraRise,0.f,20.f);
                    Edit("通常弧の上昇角度の追加（度）",w.m_highDiveExtraPitch,0.f,20.f);
                    Edit("解除後の上昇許容量の追加（m）",s->m_wireAirControlController.m_highDiveReleaseExtraHeight,0.f,35.f);
                    ImGui::TextWrapped("通常の水平移動は変更せず、高速下降の接続だけ強化。橋では張ったときの勢いの回収を強めます。実際に振り上がった接続だけ解除後の許容量を引き継ぎます。上昇を保証する高さや追加ジャンプではありません。");
                    ImGui::TreePop();
                }
                ImGui::TextWrapped("0で今回の変更前。下降速度12から効き始め、40で最大。標準1で角度と上向き速度の上限を最大4ずつ追加します。水平移動・橋・柱・戦闘には適用しません。");
                Edit("新方式：水平からの弧の角度",s->m_dualWireController.m_flowLevelPitch,8.f,18.f);
                Edit("上入力で空中射出した時の上昇補助",s->m_dualWireController.m_flowClimbAssist,0.f,1.f);
                Edit("新方式：下降からの上向き速度上限",s->m_dualWireController.m_flowRiseLimit,12.f,28.f);
                ImGui::TextWrapped("弧の角度を上げると水平移動からの持ち上がりが強くなります。上向き速度上限は、下降の勢いを上昇へ変える際の上限です。まずこの2項目を調整してください。");
                ImGui::Checkbox("下降からの切り返し操作",&s->m_dualWireController.m_skillEnabled);
                Edit("切り返し：補助量",s->m_dualWireController.m_skillStrength,0.f,1.f);
                Edit("切り返し：入力の許容時間",s->m_dualWireController.m_skillWindow,.2f,1.f);
                ImGui::TextWrapped("補助量を上げると成功時の切り返しを強め、許容時間を延ばすと下降から上昇へ入力を切り替えるタイミングが易しくなります。");
                ImGui::Text("切り返し：%s",s->m_dualWireController.m_skillRemaining>0.f?"補助中":
                    s->m_dualWireController.m_skillPending>0.f?"入力受付済み・張り待ち":
                    s->m_dualWireController.m_skillDrop>=1.f?"切り返し待ち":"待機");
                Edit("弧：曲げる強さ",s->m_dualWireController.m_normalArcStrength,0.f,1.5f);
                Edit("弧：補助時間",s->m_dualWireController.m_normalArcDuration,.15f,.8f);
                Edit("弧：上昇角度",s->m_dualWireController.m_normalArcPitch,5.f,30.f);
                Edit("弧：低空判定の高さ",s->m_dualWireController.m_normalArcLowHeight,1.f,6.f);
                ImGui::Text("弧の補助：%s",s->m_dualWireController.m_normalArcAge>=0.f?"作動中":
                    s->m_dualWireController.m_normalArcPending>=0.f?"張り待ち":"待機");
                ImGui::Checkbox("離陸・再接続後の低速加速補助",&s->m_dualWireController.m_lowSpeedAssistEnabled);
                Edit("低速補助：終了速度",s->m_dualWireController.m_lowSpeedTarget,10.f,50.f);
                Edit("低速補助：加速度",s->m_dualWireController.m_lowSpeedAcceleration,0.f,40.f);
                Edit("低速補助：持続時間",s->m_dualWireController.m_lowSpeedDuration,.1f,2.f);
                ImGui::TextWrapped("接続後の短時間だけ加速。十分な速度、壁接触、Sや延長操作では補助しません。橋では弧に沿って補助。柱と戦闘旋回は既存の速度制御を使います。");
            }
            if (tuningPage == TuningPage::Swing && ImGui::CollapsingHeader("橋・柱のスイング", ImGuiTreeNodeFlags_DefaultOpen)) {
                auto& swing=s->m_dualWireController;
                Edit("柱旋回：一周あたりの上昇量",s->m_dualWireController.m_pillarRisePerTurn,0.f,20.f);
                Edit("柱旋回：上下速度の上限",s->m_dualWireController.m_pillarRiseMaxSpeed,0.f,8.f);
                ImGui::TextWrapped("柱旋回だけ緩やかに上昇。Wで強め、Sで下降。支点の高さ付近で上昇が弱まります。設定を保存すると引き継げます。");
                if (!s->m_harbor && ImGui::Button("柱の一周試走（空中開始）")) s->StartPillarRun();
                if (!s->m_harbor && ImGui::TreeNode("街角の連続走行比較（旧方式・標準方式）")) {
                    ImGui::TextWrapped("前方へ直進 → 右手の細い柱で右折 → 出口の建物へ再射出。どちらも高度12m・速度24m/sで開始します。");
                    if (ImGui::Button("旧方式で比較開始")) s->StartCornerRun(false);
                    ImGui::SameLine();
                    if (ImGui::Button("標準方式で比較開始")) s->StartCornerRun(true);
                    for (int mode=0;mode<2;++mode) {
                        const auto& run = s->m_cornerRuns[mode];
                        ImGui::Text("%s：%u射",mode ? "標準" : "旧方式",run.shots);
                        for (unsigned i=run.shots>3 ? run.shots-3 : 0;i<run.shots;++i) {
                            const auto& shot=run.lastThree[i%3];
                            ImGui::Text("%u射目：速度 %.1f → %.1f m/s ／ 高度 %.1f → %.1f m（最高 %.1f）",
                                i+1,shot.startSpeed,shot.endSpeed,shot.startHeight,shot.endHeight,shot.peakHeight);
                        }
                    }
                    ImGui::TreePop();
                }
                if (!s->m_harbor) {
                    if(ImGui::Button("地上から比較開始（F8）"))s->ResetSwingCourse(false);
                    ImGui::SameLine();
                    if(ImGui::Button("空中・速度18から開始（F9）"))s->ResetSwingCourse(true);
                    if(ImGui::Button("橋：地上から開始"))s->ResetBridgeCourse(0);
                    ImGui::SameLine();
                    if(ImGui::Button("橋：下から（高度18）"))s->ResetBridgeCourse(1);
                    if(ImGui::Button("橋：同じ高さ（高度32）"))s->ResetBridgeCourse(2);
                    ImGui::SameLine();
                    if(ImGui::Button("橋：上から（高度45）"))s->ResetBridgeCourse(3);
                    ImGui::TextWrapped("橋の開始ボタンで標準方式に切り替え。空中開始速度は30。橋の試走中だけワイヤーの緩み回収を停止します。");
                }
                ImGui::SliderFloat("試作：初回離陸の上向き速度",&swing.m_swingLaunchUpwardSpeed,16.f,32.f);
                ImGui::SliderFloat("試作：張るときの勢い保持",&swing.m_swingCatchRetention,0.f,1.f);
                ImGui::SliderFloat("試作：初回離陸の前進速度",&swing.m_swingLaunchForwardSpeed,14.f,40.f);
                ImGui::SliderFloat("試作：初回地上離陸の待機秒数",&swing.m_swingLaunchDelay,0.f,4.f);
                ImGui::SliderFloat("試作：緩み回収速度（0で長さ維持）",&swing.m_swingSlackTakeup,0.f,60.f);
                if (swing.m_bridgeCourseActive)
                    ImGui::TextUnformatted("橋の試走中：適用値は0。保存にはスライダーの値を使います。");
                ImGui::Text("離陸まで: %.2f秒",swing.m_launchPending?swing.m_launchDelayRemainingTime:0.f);
                ImGui::Text("主支点: %s  長さ: %.2f  距離: %.2f",swing.GetSwingSide()==1?"左":swing.GetSwingSide()==2?"右":"なし",swing.m_swingLength,swing.m_swingDistance);
                ImGui::Text("張力加速度: %.2f  接続時間: %.2f",swing.m_swingTension,swing.m_swingAge);
                const auto sv=s->m_player->GetRigidbody().GetVelocity();
                ImGui::Text("速度: %.2f  上下速度: %.2f",std::sqrt(sv.x*sv.x+sv.y*sv.y+sv.z*sv.z),sv.y);
                bool enabled=swing.m_swingEnabled;
                if(ImGui::Checkbox("標準ワイヤー移動を使う",&enabled))swing.SetSwingPrototype(enabled);
                ImGui::BeginDisabled(swing.IsAnyAttached() || !enabled);
                bool inputOrbit=swing.InputOrbitEnabled();
                if(ImGui::Checkbox("キーボード比較：左右入力で旋回（OFFは従来の柱旋回）",&inputOrbit))
                    swing.SetInputOrbitEnabled(inputOrbit);
                ImGui::EndDisabled();
                ImGui::TextWrapped("比較方式はワイヤーを離して切替。左右入力を強く入れて射出すると同じ側へ接続。接続中も入力を続けると使える支点で旋回します。専用の構図演出はカメラ欄で切替できます。この移動方式の比較切替は保存しません。");
                ImGui::TextWrapped("切替時はワイヤーを解除。左クリック / RT を離すと飛翔、押すと再接続。戦闘には適用しません。");
                ImGui::SliderFloat("試作：重力倍率",&swing.m_swingGravityScale,.5f,2.f);
                ImGui::SliderFloat("試作：操舵速度（度/秒）",&swing.m_swingSteering,0.f,180.f);
                ImGui::Checkbox("試作：十分な振り上がり後の頂点で自動離脱",&swing.m_swingAutoExit);
                ImGui::TextWrapped("自動離脱OFFでは射出を離すまで保持（障害物・支点への接近時を除く）。左右入力で弧の方向を変えます。");
                ImGui::SliderFloat("試作：下降〜底の加速度",&swing.m_swingArcAcceleration,0.f,40.f);
                ImGui::SliderFloat("試作：弧の加速目標速度",&swing.m_swingArcSpeed,20.f,65.f);
                ImGui::SliderFloat("試作：追加加速度（0で無効）",&swing.m_swingAcceleration,0.f,20.f);
                ImGui::SliderFloat("試作：加速補助の目標速度",&swing.m_swingAssistSpeed,5.f,40.f);
                ImGui::Text("選択時の点数 左 %.2f / 右 %.2f（-1000は未接続）",swing.m_swingScores[0],swing.m_swingScores[1]);
                ImGui::TextWrapped("選択理由: %s",swing.m_swingDecision);
                ImGui::TextWrapped("保持・張替え: %s",swing.m_swingReleaseReason);
                ImGui::SliderFloat("試作：接続時の長さ倍率",&swing.m_swingLengthScale,.8f,1.2f);
                ImGui::SliderFloat("試作：張力の移行時間",&swing.m_swingBlend,.05f,.6f);
                ImGui::SliderFloat("試作：自動張替えの最小保持秒数",&swing.m_swingHoldTime,1.f,6.f);
            }
            if (tuningPage == TuningPage::Movement && ImGui::CollapsingHeader("ワイヤー"))
            {
                auto& w = s->m_dualWireController;
                Edit("初回離陸の上向き強さ（倍率）", s->m_wireAirControlController.m_launchStrength, .5f, 1.5f, .01f);
                Edit("初回離陸の前向き最低速度", s->m_wireAirControlController.m_launchForwardSpeed, 6.f, 22.f, .1f);
                Edit("低空復帰を始める足元の高さ", w.m_lowRecoveryHeight, .5f, 4.f, .1f);
                Edit("低空復帰の先読み時間（秒）", w.m_lowRecoveryLookAhead, 0.f, .35f, .01f);
                Edit("低空復帰の上向き目標速度", w.m_lowRecoverySpeed, 5.f, 16.f, .1f);
                Edit("再接続の牽引をなじませる時間（秒）", w.m_reconnectBlendDuration, .03f, .3f, .01f);
                ImGui::TextWrapped("低空復帰は接地前の短い補助です。Sで降下中・ワイヤー解除中・戦闘中は働きません。再接続で初回離陸や上昇枠は繰り返しません。");
                Edit("地面接触後の再離陸速度", w.m_groundRelaunchSpeed, 5.f, 24.f, .1f);
                ImGui::TextWrapped("値を上げるほど高く飛び上がります。初回の標準は1.00倍、再離陸は16です。次の離陸から反映されます。次回にも反映するには設定を保存してください。");
                if (ImGui::TreeNode("詳細：射出・牽引・仮想ワイヤー")) {
                float reattachDelay = w.m_leftWire.m_automaticReattachDelay;
                if (ImGui::DragFloat("再射出までの待ち時間（秒）", &reattachDelay, .05f, 0, 5, "%.2f", ImGuiSliderFlags_AlwaysClamp))
                    w.SetAutomaticReattachDelay(reattachDelay);
                ImGui::TextWrapped("ワイヤーが外れてから次に射出できるまでの時間です。初回の射出は待ちません。変更は次に外れた時から反映されます。");
                ImGui::Text("いずれかのワイヤーが接続中: %s", w.IsAnyAttached() ? "はい" : "いいえ");
                // 毎フレーム実値を読む一時値。UI専用の永続コピーは持たない。
                float offset = w.m_leftWire.GetAnchorHeightOffset();
                if (ImGui::SliderFloat("プレイヤーより上を狙う高さ", &offset, 0, 10, "%.2f", ImGuiSliderFlags_AlwaysClamp))
                {
                    w.m_leftWire.SetAnchorHeightOffset(offset);
                    w.m_rightWire.SetAnchorHeightOffset(offset);
                }
                float weight = w.m_leftWire.GetHeightBonusWeight();
                if (ImGui::SliderFloat("高い支点を優先する強さ", &weight, 0, 1, "%.3f", ImGuiSliderFlags_AlwaysClamp))
                {
                    w.m_leftWire.SetHeightBonusWeight(weight);
                    w.m_rightWire.SetHeightBonusWeight(weight);
                }
                ImGui::TextWrapped("左右共通。プレイヤーの高さに設定値を加えた位置を狙います。壁の端から最大0.5の余白を確保します。高さの優先点は最大12です。");
                ImGui::TextWrapped("候補は随時更新されます。接続済みの支点には次の接続から反映されます。");
                Edit("左右支点の最低間隔", w.m_minimumPhysicalAnchorSeparation, 0, 20, .1f);
                ImGui::TextWrapped("同じ壁でもこの距離以上離れていれば左右とも接続します。候補が近すぎる場合は片側だけを使用します。");
                Edit("接続直後の引っ張る加速度", w.m_pullAcceleration, 0, 200, .2f);
                Edit("引っ張り開始の待ち時間（秒）", w.m_pullDelay, 0, 2, .01f);
                Edit("減衰開始までの時間（秒）", w.m_pullFadeStartTime, 0, 2, .01f);
                Edit("減衰にかける時間（秒）", w.m_pullFadeDuration, .01f, 3, .01f);
                Edit("減衰後の引っ張る強さの倍率", w.m_sustainedPullMultiplier, 0, 1, .005f);
                Edit("引っ張りの上限速度", w.m_maximumPullSpeed, 0, 100);
                Edit("牽引方向の操作優先度", w.m_controlPullWeight, .6f, .95f, .01f);
                DirectX::XMFLOAT3 driveTarget{};
                if (w.TryGetDriveTarget(driveTarget))
                    ImGui::Text("射出時の目標地点: %.1f %.1f %.1f", driveTarget.x, driveTarget.y, driveTarget.z);
                ImGui::Text("現在の引っ張る強さの倍率: %.3f", w.GetCurrentPullMultiplier());
                ImGui::Text("現在の引っ張る加速度: %.2f", w.GetCurrentEffectivePullAcceleration());
                ImGui::Text("連続接続時間: %.2f 秒", w.GetWireConnectedTime());
                ImGui::Text("今回の接続の引っ張り経過時間: %.2f 秒", w.GetPullElapsedTime());
                Edit("到達予測後の上向き牽引の減衰時間", w.m_climbFadeDuration, 0.f, .5f, .01f);
                ImGui::Text("今回の上向き牽引加速度: %.2f", w.GetUpwardPullAcceleration());
                ImGui::Text("上向き牽引の終了: %s", w.IsAnyAttached() && w.m_climbComplete ? "はい" : "いいえ");
                ImGui::TextWrapped("現在の上昇速度で目標高度へ届くと上向き牽引を終了します。新しく射出すると再び上昇できます。W補助は牽引と合算して制限します。");
                Edit("接続直後の通過判定猶予", w.m_attachmentGraceTime, 0, .5f, .005f);
                Edit("後方支点の解除確認時間", w.m_behindConfirmationTime, 0, .3f, .005f);
                ImGui::TextDisabled("自動再接続では減衰を維持。左右の射出入力を離すとリセットします。");
                ImGui::TextWrapped("加速度は速度制限前の値です。減衰の時間は引っ張り開始後に数えます。片側の追加・付け替えでは減衰をリセットしません。");
                Edit("支点から離れる速度の維持率", w.m_outwardVelocityRetention, 0, 1, .005f);
                DirectX::XMFLOAT3 virtualAnchor{};
                const bool active = w.TryGetVirtualAnchor(virtualAnchor);
                ImGui::Text("仮想ワイヤー有効: %s", active ? "はい" : "いいえ");
                ImGui::Text("仮想ワイヤーの長さ: %.2f", w.GetVirtualWireLength());
                if (active)
                {
                    const auto position = s->m_player->GetPosition();
                    const float distance = DirectX::XMVectorGetX(DirectX::XMVector3Length(
                        DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&virtualAnchor), DirectX::XMLoadFloat3(&position))));
                    ImGui::Text("仮想支点の位置: %.2f %.2f %.2f", virtualAnchor.x, virtualAnchor.y, virtualAnchor.z);
                    ImGui::Text("仮想支点までの距離: %.2f", distance);
                    ImGui::Text("支点までの距離 − ワイヤー長: %.2f", distance - w.GetVirtualWireLength());
                }
                Edit("仮想ワイヤーの巻き取り速度", w.m_virtualReel.reelSpeed, 0, 100);
                Edit("仮想ワイヤーの伸ばす速度", w.m_virtualReel.extendSpeed, 0, 100);
                Edit("接続時の自動巻き取り速度", w.m_virtualReel.automaticSpeed, 0, 100);
                Edit("自動巻き取りの継続時間（秒）", w.m_virtualReel.automaticDuration, 0, 5, .01f);
                Edit("自動巻き取りの待ち時間（秒）", w.m_virtualReel.automaticDelay, 0, 2, .01f);
                DrawWire(w.m_leftWire, "左ワイヤー", s->m_player->GetPosition());
                DrawWire(w.m_rightWire, "右ワイヤー", s->m_player->GetPosition());
                ImGui::TreePop();
                }
            }
            if (tuningPage == TuningPage::Movement && ImGui::CollapsingHeader("ワイヤー移動中の空中操作"))
            {
                auto& a = s->m_wireAirControlController;
                ImGui::Checkbox("飛行・柱旋回で建物の角を避ける", &a.m_cornerAssistEnabled);
                ImGui::Checkbox("低い屋根の縁を越える補助", &a.m_roofAssistEnabled);
                ImGui::Checkbox("補助予測線（赤：衝突、緑：進路）", &a.m_clearanceDebug);
                Edit("障害物の先読み時間（秒）",a.m_clearanceLookAhead,.1f,.6f,.01f);
                Edit("角を避ける最大横幅（体幅以内）",a.m_cornerOffset,.1f,2.f,.1f);
                Edit("角を避ける旋回速度（度／秒）",a.m_cornerTurnRate,10.f,180.f,1.f);
                Edit("屋根補助で越える段差の上限",a.m_roofRiseLimit,.1f,2.f,.1f);
                Edit("屋根補助の上向き加速度上限",a.m_roofAcceleration,0.f,60.f,1.f);
                Edit("高所降下：下降が続く待ち時間（秒）", a.m_diveDelay, 0.f, 4.f, .05f);
                Edit("高所降下：必要な足元の余裕", a.m_diveClearance, 3.f, 50.f, .5f);
                Edit("高所降下：追加の下向き加速度", a.m_diveAcceleration, 0.f, 40.f, .5f);
                Edit("高所降下：追加加速を終える下降速度", a.m_diveSpeedLimit, 5.f, 100.f, 1.f);
                ImGui::TextWrapped("屋上からの飛び降りにも適用。下降が続くと追加加速し、設定速度の手前25％で滑らかに弱まります。速度上限ではなく、通常の重力はその後も継続。低空・接続中・戦闘中は追加加速しません。");
                ImGui::Text("移動状態: %s  操作: %s", a.IsTraversalActive() ? "ワイヤー移動中" : "通常", a.CanControl() ? "有効" : "制限中");
                ImGui::Text("仮想ワイヤー有効: %s", s->m_dualWireController.IsAnyAttached() ? "はい" : "いいえ");
                ImGui::Text("速さ: %.2f  旋回倍率: %.3f", a.m_currentSpeed, a.m_currentSteeringMultiplier);
                ImGui::Text("移動方向: %.2f %.2f %.2f", a.m_velocityDirection.x, a.m_velocityDirection.y, a.m_velocityDirection.z);
                ImGui::Text("マウスの指示方向: %.2f %.2f %.2f", a.m_cameraDirection.x, a.m_cameraDirection.y, a.m_cameraDirection.z);
                ImGui::Text("目標方向: %.2f %.2f %.2f", a.m_desiredDirection.x, a.m_desiredDirection.y, a.m_desiredDirection.z);
                ImGui::Text("A/D: %.0f  W/S: %.0f", a.m_horizontalInput, a.m_verticalInput);
                if (ImGui::TreeNode("詳細：空中操舵・上下補助")) {
                Edit("マウス方向へ曲がる強さ", a.m_cameraSteeringStrength, 0, 2, .01f);
                Edit("低速時の旋回速度（度／秒）", a.m_lowSpeedTurnRate, 0, 240, 1);
                Edit("高速時の旋回倍率", a.m_highSpeedSteeringMultiplier, 0, 1, .01f);
                Edit("低速とする速さ", a.m_lowSpeedReference, 0, 50);
                Edit("高速とする速さ", a.m_highSpeedReference, 1, 100);
                Edit("A/Dの左右補正角（度）", a.m_horizontalCorrectionDegrees, 0, 60, .5f);
                Edit("W/Sの上下補助加速度", a.m_verticalAssistAcceleration, 0, 12, .1f);
                ImGui::Checkbox("橋スイング解除後のW補助を弱める",&a.m_bridgeWAssistFade);
                Edit("橋解除：W補助を維持する秒数",a.m_bridgeWHold,0.f,1.f,.01f);
                Edit("橋解除：W補助が弱まる秒数",a.m_bridgeWFade,.05f,2.f,.01f);
                Edit("橋解除：最後のW補助倍率",a.m_bridgeWFinal,0.f,1.f,.01f);
                Edit("橋解除：上昇から前進への振分率",a.m_bridgeForwardTransfer,0.f,1.f,.01f);
                ImGui::TextWrapped("橋の手動解除後だけ適用。Wを押し直しても時間は戻りません。振分率1で従来どおり、0で前進への追加なし。既存の水平速度は直接減速しません。");
                Edit("上向き補助の重力に対する上限", a.m_upwardGravityFraction, 0, .9f, .01f);
                Edit("接続直後のW補助時間（秒）", a.m_launchSteeringDuration, 0, .8f, .01f);
                Edit("接続直後のW補助加速度", a.m_launchSteeringAcceleration, 0, 30, .1f);
                Edit("上下補助が効く角度の限界（度）", a.m_maximumFlightPitchDegrees, 0, 80, .5f);
                Edit("上下旋回の倍率", a.m_verticalTurnMultiplier, 0, 1, .01f);
                Edit("未接続時の上下旋回倍率", a.m_freeFlightVerticalMultiplier, 0, 1, .01f);
                Edit("入力のなじませ時間（秒）", a.m_inputBlendTime, .01f, .5f, .01f);
                Edit("未接続時の旋回倍率", a.m_freeFlightSteeringMultiplier, 0, 1, .01f);
                Edit("接続切替のなじませ時間（秒）", a.m_connectionBlendTime, .01f, .5f, .01f);
                Edit("空中操作できる最低速度", a.m_minimumControlSpeed, 0, 10);
                ImGui::Checkbox("最低水平速度の補助を使う", &a.m_enableMinimumHorizontalSpeedAssist);
                Edit("補助する最低水平速度", a.m_minimumAssistedSpeed, 0, 30);
                Edit("速度補助の加速度", a.m_speedAssistAcceleration, 0, 50);
                ImGui::TextWrapped("狙った進路へ滑らかに曲がります。Wは接続直後に強く上向きの軌道を補助し、その後は重力より弱い補助になります。W/Sを離すと上下補助は止まります。カメラの上下角だけでは落下を補正しません。");
                ImGui::TreePop();
                }
            }
            if (tuningPage == TuningPage::Input && ImGui::CollapsingHeader("コントローラー"))
            {
                auto& c = s->m_cameraController;
                ImGui::SliderFloat("右スティック左右速度（度／秒）", &c.m_gamepadYawSpeed,30.f,360.f);
                ImGui::SliderFloat("右スティック上下速度（度／秒）", &c.m_gamepadPitchSpeed,30.f,240.f);
                ImGui::SliderFloat("右ドラッグのカメラ感度", &c.m_mouseSensitivityDegrees,
                    .001f, .05f, "%.3f 度/px", ImGuiSliderFlags_AlwaysClamp);
                ImGui::SliderFloat("左スティックのデッドゾーン",&Input::moveDeadzone,.05f,.4f);
                ImGui::SliderFloat("右スティックのデッドゾーン",&Input::lookDeadzone,.05f,.4f);
                ImGui::SliderFloat("右スティックの反応曲線",&Input::lookExponent,1.f,3.f);
                ImGui::SliderFloat("トリガー押下の境界",&Input::triggerPress,.15f,.5f);
                ImGui::SliderFloat("トリガー解除の境界",&Input::triggerRelease,.01f,.14f);
                ImGui::SliderFloat("上下を意図した入力の境界",&Input::verticalIntentThreshold,.15f,.6f);
                ImGui::SliderFloat("上下意図の解除比率",&Input::verticalIntentReleaseRatio,.1f,.9f);
                ImGui::TextWrapped("反応曲線は1で直線。大きくすると浅い倒し量で細かく狙えます。上下の境界は射出・低空復帰・速度維持・屋根越え・落下補助の共通判定です。解除境界は開始境界×解除比率。操舵量は変えません。設定を保存すると次回起動にも反映できます。");
            }
            if (tuningPage == TuningPage::Camera && ImGui::CollapsingHeader("カメラ"))
            {
                auto& c = s->m_cameraController;
                ImGui::Checkbox("3×3構図ガイドを表示", &c.m_showCompositionGrid);
                if (ImGui::TreeNode("通常飛行・基本追従")) {
                    DrawFlightCamera(c.m_flightCameraSettings);
                    if (ImGui::TreeNode("キャラの表示倍率")) {
                        auto& scale = s->m_playerViewScale;
                        Edit("地上・離陸準備", scale.ground, 1.f, WirePlaygroundScene::MaxPlayerViewScale, .01f);
                        Edit("通常飛行・自由落下", scale.flight, 1.f, WirePlaygroundScene::MaxPlayerViewScale, .01f);
                        Edit("橋スイング", scale.bridge, 1.f, WirePlaygroundScene::MaxPlayerViewScale, .01f);
                        Edit("柱旋回", scale.pillar, 1.f, WirePlaygroundScene::MaxPlayerViewScale, .01f);
                        ImGui::TextWrapped("1.00で従来の距離。画角を保ったままカメラを寄せます。壁際や画面端では全身が映る範囲に抑えます。");
                        ImGui::TreePop();
                    }
                    DrawCameraMode(c.m_normalSettings, "地上・通常の基本値", true);
                    DrawCameraMode(c.m_wireSettings, "ワイヤー飛行の基本値", false);
                    ImGui::Checkbox("移動に応じて視点を自動回転（通常はオフ）", &c.m_enableAutomaticFlightAngles);
                    ImGui::Checkbox("パッド通常飛行：左スティック操舵・進行方向にカメラ追従", &c.m_enableNormalFlightFollow);
                    Edit("通常飛行：左スティックで進路を回す速さ（度/秒）", c.m_flightSteeringDegreesPerSecond, 0.f, 240.f, 1.f);
                    ImGui::BeginDisabled(!c.m_enableAutomaticFlightAngles);
                    ImGui::SliderAngle("上昇時に上へ向ける角度", &c.m_upwardTraversalPitch, 0, 12, "%.1f 度", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::SliderAngle("下降時に下へ向ける角度", &c.m_downwardTraversalPitch, 0, 10, "%.1f 度", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::SliderAngle("敵旋回時に上へ向ける角度", &c.m_combatTraversalPitch, 0, 12, "%.1f 度", ImGuiSliderFlags_AlwaysClamp);
                    ImGui::SliderAngle("敵の高さによる追加角度", &c.m_combatHeightPitch, 0, 12, "%.1f 度", ImGuiSliderFlags_AlwaysClamp);
                    Edit("上下構図のなじませ速度", c.m_traversalPitchBlendSpeed, .5f, 15, .1f);
                    ImGui::EndDisabled();
                    ImGui::TextWrapped("上下構図は表示カメラだけに反映します。操作方向は変えず、右ドラッグ中は自動補正を解除します。");
                    if(ImGui::TreeNode("空中移動の共通カメラ距離")) {
                        ImGui::Checkbox("接続・解除で距離の基準を変えない",&c.m_unifiedTraversalDistance);
                        ImGui::TextWrapped("通常飛行・橋・柱の旋回で同じ速度の距離を共有します。距離は「ワイヤー飛行の基本値」で調整します。OFFで従来方式と比較できます。壁際・手動操作・戦闘を優先し、着地後は通常距離へ滑らかに戻ります。設定保存に対応。");
                        ImGui::TreePop();
                    }
                    if(ImGui::TreeNode("通常ワイヤー：弧の構図")) {
                        ImGui::Checkbox("通常移動の弧を画面内の上下移動で見せる",&c.m_normalArcCameraEnabled);
                        Edit("底で下へ・上昇で上へ動かす量##normalArc",c.m_normalArcFrameAmount,0.f,.3f);
                        ImGui::TextWrapped("通常ワイヤーの弧の補助が働く区間だけ適用。橋より控えめで、角度補正は最大3度。OFFで比較できます。解除・弧の終了後は滑らかに戻り、手動操作・壁回避・戦闘・旋回の構図を優先します。設定保存に対応。");
                        ImGui::TreePop();
                    }
                    if(ImGui::TreeNode("通常飛行：上昇・方向転換")) {
                        Edit("上昇時の見上げ上限（度）",c.m_climbLookDegrees,0.f,20.f,.5f);
                        Edit("高速ターンの傾き補助",c.m_fastTurnBank,0.f,1.f,.05f);
                        ImGui::TextWrapped("各項目を0にすると従来の動きに戻ります。上昇中はキャラを下に寄せて次の屋上を見せます。");
                        ImGui::TextWrapped("傾き補助は自動回転と旋回時の傾きがONのときに働きます。");
                        ImGui::Separator();
                        ImGui::Checkbox("曲がる先を広く見せる",&c.m_flightSideEnabled);
                        Edit("横に寄せる量",c.m_flightSideAmount,0.f,.5f);
                        Edit("横寄せを戻す時間（秒）",c.m_flightSideReturn,.1f,2.f);
                        ImGui::Checkbox("高所からの振り上がりでキャラを上に寄せる",&c.m_flightRiseEnabled);
                        Edit("上に抜ける量",c.m_flightRiseAmount,0.f,.4f);
                        Edit("上寄せを戻す時間（秒）",c.m_flightRiseReturn,.1f,3.f);
                        ImGui::TreePop();
                    }
                    ImGui::TreePop();
                }
                if (ImGui::TreeNode("橋・柱スイング")) {
                    Edit("キャラの高さ（画面上端から％）",c.m_rearSwingHeightPercent,40.f,80.f);
                    if (ImGui::TreeNode("弧のカメラ（旋回・振り上がり）")) {
                        auto& camera = s->m_cameraController;
                        Edit("旋回追従を始める角度（度）",camera.m_swingTurnStart,0.0f,45.0f);
                        Edit("追従が最大になるまでの角度幅（度）",camera.m_swingTurnFade,1.0f,90.0f);
                        Edit("最大旋回速度（度/秒）",camera.m_swingYawRate,0.0f,540.f);
                        Edit("旋回の反応速度（大きいほど速い）",camera.m_swingYawResponse,0.1f,30.f);
                        Edit("見上げを始める上昇速度（m/s）",camera.m_swingRiseStart,0.0f,12.0f);
                        Edit("見上げが最大になるまでの速度幅（m/s）",camera.m_swingRiseFade,1.0f,40.0f);
                        Edit("最大見上げ角度（度）",camera.m_swingPitchMax,0.0f,45.f);
                        Edit("見上げの反応速度（大きいほど速い）",camera.m_swingPitchResponse,0.1f,20.0f);
                        ImGui::TreePop();
                    }
                    if(ImGui::TreeNode("左右入力旋回のカメラ")) {
                        ImGui::Checkbox("左右入力旋回の演出を使う",&c.m_inputOrbitCameraEnabled);
                        Edit("旋回の外側にキャラを寄せる量",c.m_turnViewHorizontal,0.f,.5f);
                        Edit("旋回中にキャラを下に寄せる量",c.m_turnViewVertical,0.f,.5f);
                        Edit("演出開始の旋回速度（度/秒）",c.m_turnViewStart,0.f,90.f);
                        Edit("演出が最大になるまでの速度幅",c.m_turnViewRange,1.f,180.f);
                        Edit("深い旋回での追従の遅れ",c.m_turnViewLag,0.f,.7f);
                        ImGui::TreePop();
                    }
                    if (ImGui::TreeNode("柱旋回の進路予測")) {
                        auto& lead = c.m_pillarExit;
                        ImGui::Checkbox("離したときの進路を先読みする", &lead.enabled);
                        if (!c.m_enableAutomaticFlightAngles)
                            ImGui::TextDisabled("通常飛行・基本追従の自動回転がオフです。");
                        else if (!c.m_inputOrbitCameraEnabled)
                            ImGui::TextDisabled("左右入力旋回のカメラ演出がオフです。");
                        ImGui::BeginDisabled(!lead.enabled);
                        Edit("先読み時間（秒）", lead.seconds, 0.f, .4f, .005f);
                        Edit("水平距離の上限（m）", lead.maxDistance, 0.f, 15.f, .1f);
                        Edit("進路へ寄せる強さ", lead.strength, 0.f, 1.f, .01f);
                        Edit("左右の補正上限（度）", lead.maxDegrees, 0.f, 10.f, .1f);
                        Edit("反応時間（秒・小さいほど速い）", lead.responseSeconds, .05f, .5f, .005f);
                        ImGui::EndDisabled();
                        ImGui::TextWrapped("ワイヤーを離した先が中央から外れるときだけ左右の構図を調整します。手動操作と壁回避を優先します。");
                        if (ImGui::Button("柱の進路予測を初期値に戻す")) lead = {};
                        ImGui::TreePop();
                    }
                    if(ImGui::TreeNode("橋スイング：下降から上昇のカメラ")) {
                        ImGui::Checkbox("橋の弧を見せる演出",&c.m_bridgeArcCameraEnabled);
                        Edit("下降時の最大下向き角度（度）",c.m_bridgeDownPitch,0.f,14.f);
                        Edit("上昇時の最大見上げ角度（度）",c.m_bridgeUpPitch,0.f,24.f);
                        Edit("弧への反応速度（大きいほど速い）",c.m_bridgePitchResponse,.5f,15.f);
                        Edit("離した後の復帰時間（95％・秒）",c.m_bridgeReturnTime,.1f,2.f);
                        Edit("底で下へ・上昇で上へ動かす量",c.m_bridgeFrameAmount,0.f,.45f);
                        ImGui::TextWrapped("張った橋ワイヤーで下降を経たときに適用。既存の見上げ補正を置き換えます。OFFで従来と比較。手動操作・壁回避を優先し、移動の軌道は変えません。");
                        ImGui::TreePop();
                    }
                    if(ImGui::TreeNode("旋回時のカメラの傾き")) {
                        ImGui::Checkbox("曲がり方とワイヤー方向で傾ける",&c.m_turnRollEnabled);
                        ImGui::SliderAngle("最大傾き（度）##turnRoll",&c.m_wireSettings.maximumRoll,0,10);
                        Edit("傾き始める旋回速度（度/秒）",c.m_rollTurnStart,0.f,60.f);
                        Edit("最大までの旋回速度幅（度/秒）",c.m_rollTurnRange,5.f,180.f);
                        Edit("ワイヤー方向の影響",c.m_rollLineInfluence,0.f,1.f);
                        Edit("傾きの反応速度",c.m_wireSettings.rollSpeed,.1f,20.f);
                        Edit("水平への復帰時間（95％・秒）",c.m_rollReturnTime,.1f,2.f);
                        ImGui::TextWrapped("直線の横移動では傾けず、実際の旋回で反応。自動回転の全体設定がONのとき有効。手動カメラと戦闘を優先し、解除後は水平へ戻ります。設定保存に対応。");
                        ImGui::TreePop();
                    }
                    ImGui::TreePop();
                }
                if (ImGui::TreeNode("加速・高速飛行")) {
                    auto& flight = c.m_flightCameraSettings;
                    Edit("視野角の上限（度）", c.m_maximumFieldOfView, 40, 110);
                    if (ImGui::TreeNode("通常飛行の速度域・加速判定（共通）")) {
                        auto& trigger = flight.acceleration;
                        ImGui::TextWrapped("速度域は基本画角と加速演出に共通です。加速時の画角と時間差の引きは、全体の速さと水平の速さのうち、伸びが大きい方に反応します。");
                        Edit("反応を始める速度（m/s）", c.m_speedFieldOfViewStart, 0, 60, .5f);
                        Edit("基本の反応が最大になる速度（m/s）", c.m_speedFieldOfViewMaximum, 1, 100, .5f);
                        Edit("全体の加速度の開始値（m/s²）", trigger.totalStart, 0.f, 60.f, .5f);
                        Edit("全体の加速度の幅（m/s²）", trigger.totalRange, 1.f, 120.f, .5f);
                        Edit("水平加速度の開始値（m/s²）", trigger.horizontalStart, 0.f, 30.f, .5f);
                        Edit("水平加速度の幅（m/s²）", trigger.horizontalRange, 1.f, 50.f, .5f);
                        ImGui::Text("最大になる加速度　全体 %.1f　水平 %.1f m/s²",
                                    trigger.totalStart + trigger.totalRange, trigger.horizontalStart + trigger.horizontalRange);
                        if (ImGui::Button("加速判定を初期値に戻す")) trigger = {};
                        ImGui::TreePop();
                    }
                    if (ImGui::TreeNode("画角 ― 速度・巡航・加速")) {
                        auto& f = flight.speedFov;
                        ImGui::Checkbox("速度に合わせて画角を変える", &c.m_speedFieldOfViewEnabled);
                        ImGui::BeginDisabled(!c.m_speedFieldOfViewEnabled);
                        Edit("速度による画角の追加（度）", c.m_speedFieldOfViewAmount, 0, 18.f, .1f);
                        Edit("高速域まで変化を延ばす速度幅（m/s）", c.m_fastFlightRange, 0.f, 40.f, .5f);
                        Edit("広がる応答時間（秒）", c.m_speedFieldOfViewRiseTime, .05f, 2.f, .05f);
                        Edit("戻る応答時間（秒）", c.m_speedFieldOfViewFallTime, .05f, 2.f, .05f);
                        ImGui::Separator();
                        ImGui::Checkbox("巡航時に抑えて加速時に広げる", &f.enabled);
                        ImGui::BeginDisabled(!f.enabled);
                        Edit("巡航時に抑える角度（度）", f.reserveDegrees, 0.f, 7.f, .1f);
                        Edit("加速時に広げる強さ（度）", f.burstDegrees, 0.f, 10.f, .1f);
                        Edit("広がる時間（秒）", f.riseTime, .04f, 1.f, .01f);
                        Edit("広がりを保つ時間（秒）", f.holdTime, 0.f, .4f, .01f);
                        Edit("巡航に戻る時間（秒）", f.returnTime, .1f, 1.5f, .01f);
                        ImGui::TextWrapped("ワイヤーが張る演出と重なった場合は、強い方の画角を使います。");
                        ImGui::EndDisabled();
                        if (ImGui::Button("巡航と加速の画角差を初期値に戻す")) f = {};
                        ImGui::EndDisabled();
                        ImGui::TreePop();
                    }
                    if (ImGui::TreeNode("距離 ― 急加速時の引き")) {
                        ImGui::Checkbox("急加速と同時に引く", &c.m_accelerationCameraEnabled);
                        ImGui::BeginDisabled(!c.m_accelerationCameraEnabled);
                        Edit("急加速で引く上限（m）", c.m_accelerationDistanceMax, 0.f, 4.f);
                        Edit("引き始める加速度（m/s²）", c.m_accelerationStart, 0.f, 60.f);
                        Edit("最大までの加速度幅（m/s²）", c.m_accelerationRange, 1.f, 120.f);
                        Edit("離れる時間（90％まで・秒）", c.m_accelerationRiseTime, .03f, .5f);
                        Edit("追いつく時間（95％まで・秒）", c.m_accelerationReturnTime, .1f, 4.f);
                        ImGui::EndDisabled();
                        ImGui::TextWrapped("橋や柱でも全体の速さが増した時に反応します。ここでの調整は画角に影響しません。");
                        ImGui::TreePop();
                    }
                    if (ImGui::TreeNode("距離 ― 通常飛行の時間差の引き")) {
                        auto& surge = flight.surge;
                        ImGui::Checkbox("加速時に少し遅れて引く", &surge.enabled);
                        ImGui::BeginDisabled(!surge.enabled);
                        Edit("最大の引き（m）", surge.pullback, 0.f, 1.5f, .01f);
                        Edit("加速を検出してからの待ち時間（秒）", surge.delay, 0.f, .20f, .005f);
                        Edit("引く時間（秒）", surge.riseTime, .04f, .40f, .01f);
                        Edit("戻る時間（90％まで・秒）", surge.returnTime, .10f, 1.f, .01f);
                        ImGui::EndDisabled();
                        if (ImGui::Button("時間差の引きを初期値に戻す")) surge = {};
                        ImGui::TextWrapped("画角や急加速時の引きをオフにしても使えます。すでに引いた距離を差し引き、壁と手動操作を優先します。");
                        ImGui::TreePop();
                    }
                    if (ImGui::TreeNode("ロックオン中のみの画角")) {
                        Edit("通常の高速時（度）", c.m_normalSettings.highSpeedFieldOfView, 40, 100);
                        Edit("ワイヤーの高速時（度）", c.m_wireSettings.highSpeedFieldOfView, 40, 100);
                        Edit("ワイヤーブーストの加算（度）", c.m_wireSettings.boostFieldOfView, 0, 10);
                        ImGui::TreePop();
                    }
                    ImGui::TreePop();
                }
                if (ImGui::TreeNode("高所落下")) {
                    if (ImGui::TreeNode("高所落下・下降入力のカメラ")) {
                        ImGui::Checkbox("高所落下の視点演出", &c.m_fallCameraEnabled);
                        ImGui::BeginDisabled(!c.m_fallCameraEnabled);
                        auto& dive = c.m_flightCameraSettings.dive;
                        ImGui::Checkbox("急降下で足側から見下ろす", &dive.enabled);
                        ImGui::BeginDisabled(!dive.enabled);
                        Edit("水平から下を向く角度（度）", dive.pitchDegrees, 40.f, 68.f, .1f);
                        Edit("キャラの中心までの距離（m）", dive.distance, 2.f, 4.f, .05f);
                        Edit("最大速度で寄る時間（90％・秒）", dive.approachTime, .08f, 1.f, .01f);
                        ImGui::TextWrapped("下降速度が %.1f m/s に達したときの目標です。距離を小さくするとキャラが大きく映ります。", c.m_fallCameraMaxSpeed);
                        if (ImGui::Button("足側からの見下ろしを初期値に戻す")) dive = {};
                        ImGui::EndDisabled();
                        if (ImGui::TreeNode("開始条件と基本の補正")) {
                            Edit("地面・屋根からの開始高さ（m）", c.m_fallCameraHeight, 3.f, 160.f);
                            Edit("高さによる強まりの幅（m）", c.m_fallCameraHeightRange, 1.f, 100.f);
                            Edit("開始する下降速度（m/s）", c.m_fallCameraSpeed, 1.f, 50.f);
                            Edit("演出が最大になる下降速度（m/s）", c.m_fallCameraMaxSpeed, 2.f, 120.f);
                            Edit("落下継続の待ち時間（秒）", c.m_fallCameraDelay, 0.f, 3.f);
                            Edit("下向きの補正量（度）", c.m_fallCameraPitch, 0.f, 35.f);
                            Edit("左スティック下／Sで加える角度（度）", c.m_fallInputPitch, 0.f, 24.f);
                            Edit("下を向く時間（95％・秒）", c.m_fallCameraRiseTime, .1f, 2.f);
                            Edit("戻る時間（95％・秒）", c.m_fallCameraReturnTime, .1f, 2.f);
                            Edit("画角を狭める量（度）", c.m_diveFovReduction, 0.f, 18.f, .1f);
                            Edit("追従距離を縮める量（m）", c.m_diveDistanceReduction, 0.f, ThirdPersonCameraController::MaxDiveDistanceReduction, .05f);
                            ImGui::TextWrapped("足側からの見下ろしをオフにすると、この基本補正だけで落下します。");
                            ImGui::TreePop();
                        }
                        if (ImGui::TreeNode("ワイヤーが張った後の復帰")) {
                            Edit("画角が80％開く時間（秒）", c.m_catchFovTime80, .05f, 1.5f, .01f);
                            Edit("距離が戻り始めるまで（秒）", c.m_catchDistanceDelay, 0.f, .5f, .01f);
                            Edit("距離が戻り始めて80％戻る時間（秒）", c.m_catchDistanceTime80, .05f, 1.5f, .01f);
                            ImGui::TreePop();
                        }
                        ImGui::EndDisabled();
                        ImGui::TreePop();
                    }
                    ImGui::Checkbox("落下速度に連動する画角", &c.m_fallFieldOfViewEnabled);
                    Edit("落下時の画角追加（度）",c.m_fallFieldOfViewAmount,0.f,18.f,.1f);
                    Edit("落下画角が始まる下降速度",c.m_fallFieldOfViewStart,0.f,40.f,.5f);
                    Edit("落下画角が最大になる下降速度",c.m_fallFieldOfViewMaximum,1.f,100.f,.5f);
                    ImGui::TextWrapped("通常飛行・スイング中に適用。速度画角との加算ではなく大きい方を採用し、視野角上限を守ります。広がる／戻る応答時間は「加速・高速飛行」と共通です。自動回転は追加しません。");
                    ImGui::TreePop();
                }
                if (ImGui::TreeNode("壁際・遮蔽")) {
                    ImGui::Checkbox("全身が映る位置へカメラを退避", &c.m_enableCharacterFraming);
                    ImGui::Checkbox("壁に沿ってカメラを滑らせる", &c.m_enableWallSlide);
                    ImGui::Text("壁沿い移動: %s", c.m_wallSlideApplied ? "適用中" : "待機");
                    Edit("全身表示への切替速度", c.m_framingBlendSpeed, .5f, 24.f);
                    Edit("壁への接近を予測する時間（秒）", c.m_wallPredictionSeconds, 0, .6f, .01f);
                    Edit("壁の予測距離の上限", c.m_wallPredictionMaxDistance, 0, 12.f, .1f);
                    ImGui::TextWrapped("移動先の壁を先読みして早めに退避します。右ドラッグ中とその直後は手動操作を優先します。");
                    ImGui::Text("全身の画面内・遮蔽チェック: %s", c.m_characterFullyVisible ? "確保" : "調整中／空間不足");
                    Edit("カメラの衝突判定半径", c.m_collisionRadius, .05f, 1, .01f);
                    Edit("障害物から確保する余白", c.m_collisionPadding, 0, 1, .01f);
                    Edit("最短カメラ距離", c.m_minimumDistance, .1f, 5);
                    Edit("障害物を離れた後の復帰速度", c.m_returnSpeed, .1f, 20);
                    Edit("構図切替時の接近・後退速度上限", c.m_maximumReturnSpeed, .1f, 20);
                    ImGui::TextWrapped("壁で近づいた直後は待ち時間を置き、速度上限を守って元の距離へ戻ります。壁へのめり込みを防ぐ接近は即時です。");
                    Edit("接近後に距離を保つ時間（秒）", c.m_collisionReleaseDelay, 0, .5f, .005f);
                    ImGui::TreePop();
                }
                if (ImGui::TreeNode("戦闘・ロックオン")) {
                    ImGui::Checkbox("敵ロックオン旋回の構図", &c.m_enableOrbitComposition);
                    ImGui::TextWrapped("旋回中のみ左下を目安に構図を調整。右ドラッグと壁回避を優先します。");
                    ImGui::TreePop();
                }
            }
            if (tuningPage == TuningPage::Movement && ImGui::CollapsingHeader("壁への衝突・壁蹴り"))
            {
                auto& w = s->m_wallImpactController;
                const auto state = w.GetState();
                ImGui::Text("状態: %s", state == WallImpactState::Pending ? "壁蹴り入力待ち" : state == WallImpactState::KickHold ? "壁蹴り後の接続維持中" : "通常");
                ImGui::Text("直近の衝突の正面度: %.3f", s->m_debugLastImpactDot);
                Edit("正面衝突とする基準", s->m_wallSlideSettings.frontalImpactThreshold, 0, 1, .005f);
                Edit("壁滑り時の速度維持率", s->m_wallSlideSettings.speedRetention, 0, 1, .005f);
                Edit("強い衝突とする最低速度", w.minimumHardImpactSpeed, 1, 100);
                Edit("壁蹴り入力の先行受付（秒）", w.inputBuffer, .01f, .5f, .005f);
                Edit("衝突後の壁蹴り受付（秒）", w.afterImpactWindow, .01f, .5f, .005f);
                Edit("壁蹴り失敗時の速度維持率", w.failureSpeedRetention, 0, 1, .005f);
                Edit("失敗時に壁から離れる速度", w.separationSpeed, 0, 5);
                Edit("壁蹴りの上向き速度", w.kickUpSpeed, 0, 30);
                Edit("壁蹴りで壁から離れる速度", w.kickAwaySpeed, 0, 10);
                Edit("壁蹴り後の接続維持時間（秒）", w.wireHoldTime, 0, .5f, .005f);
                Edit("壁蹴り後の操作回復時間（秒）", w.recoveryTime, 0, 1, .005f);
            }
            if (tuningPage == TuningPage::Movement && ImGui::CollapsingHeader("ガスブースト"))
            {
                auto& b = s->m_gasBoostController;
                ImGui::Text("ブースト中: %s   ガス: %.1f / %.1f", b.IsBoosting() ? "はい" : "いいえ", b.GetCurrentGas(), b.GetMaximumGas());
                Edit("ブーストの加速度", b.m_boostForce, 0, 200, .2f);
                Edit("ブーストの上向き補正（度）", b.m_upwardBiasDegrees, 0, 10, .1f);
                ImGui::SliderFloat("ブースト方向の慣性割合", &b.m_velocityWeight, 0, 1, "%.2f", ImGuiSliderFlags_AlwaysClamp);
                ImGui::TextWrapped("通常移動は操作カメラ75％・速度方向25％。敵への接続・攻撃中は速度方向75％を維持します。速度上限付近では追加加速が弱まります。既存速度は削りません。Shift中のガス消費は継続します。");
                Edit("ブーストの追加加速を止める速度", b.m_maximumSpeed, 1, 100);

            }
            ImGui::EndChild();
        }
    }
    ImGui::PopItemWidth();
    ImGui::End();
    if (auto* s = dynamic_cast<WirePlaygroundScene*>(scene); s && s->m_cameraController.m_showCompositionGrid)
    {
        const auto size = ImGui::GetIO().DisplaySize;
        auto* draw = ImGui::GetBackgroundDrawList();
        for (int i=1;i<3;++i)
        {
            draw->AddLine(ImVec2(size.x*i/3,0),ImVec2(size.x*i/3,size.y),IM_COL32(255,255,255,100));
            draw->AddLine(ImVec2(0,size.y*i/3),ImVec2(size.x,size.y*i/3),IM_COL32(255,255,255,100));
        }
        draw->AddRect(ImVec2(size.x*.285f,size.y*.615f),ImVec2(size.x*.385f,size.y*.715f),
            IM_COL32(80,220,255,180));
    }
    ImGuiBackend::SetDebugOverlayVisible(visible);
}
#endif
