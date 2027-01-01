#pragma once
#include "KitScene/Environment/EnvironmentDesc.h"
#include "KitUI/HUD/ActorHud.h"
#include "Project.h"
#include "KitScene/Layout/SceneLayoutDesc.h"
#include "StateGraphView.h"
#include "ActionInspector.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitScript/LuaEngine.h"
#include "Engine/Core/Application.h"
#include "Camera/CameraManager.h"
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace character_designer
{

// One sandbox per test. Use a separate target and the same runtime as Run.
class RuntimePreview final
{
    toy::SimulationMode mode{toy::SimulationMode::Running};
    toy::CameraManager& cameras;
    toy::CameraHandle previous;
    std::unique_ptr<toy::kit::Character> target, enemy;
    toy::kit::LuaLog console;
    bool autoAgent{true};
    std::string pinned;
    ActionLab lab;
    std::unique_ptr<toy::Actor> mPreviewFloor;
    std::shared_ptr<toy::kit::EventBus> bus{std::make_shared<toy::kit::EventBus>()};
    std::unique_ptr<rt::CharacterRuntime> actor;
    toy::kit::HudBindings mBindings;
    toy::kit::ActorHud mActorHud{mBindings};
    std::string single, previousState;
    bool stepped{}, present{true};
    std::string selected, reloadStatus;
    rt::StateGraph definition;
    rt::CharacterResolver resolver;
    bool hasScripts{}, sampleRoute{};
    std::vector<std::string> ids;
    std::vector<std::string> history, actions;
    int operation{};
public:
    std::string lastAction;
    // 編集中のキャラクターを動かすため、プロジェクトの定義を使ってプレビュー用の実行環境を構築する。
    RuntimePreview(toy::Application& app, const Project& project, const CharacterDesc& c,
                   rt::StateGraph draft, const CharacterDesc& other, Vector3 position, std::string action = {}, bool actionLab = false,
                   const BehaviorDraft* edits = nullptr, std::string motionKey = {}, rt::MoveToRequest destination = {2.f, 0.f},
                   rt::DodgeRequest direction = {1.f, 0.f},
                   const toy::kit::HudLayoutDesc& hud = {},
                   const toy::kit::MeshRendering& rendering = {});
    ~RuntimePreview();
    toy::kit::Character& Body() const { return actor->GetBody(); }
    float AttackRange() const { return actor->AttackRange(); }
    const auto& Machine() const { return actor->Machine(); }
    toy::SimulationMode Mode() const { return mode; }
    void SetPaused(bool paused) { mode = paused ? toy::SimulationMode::Paused : toy::SimulationMode::Running; }
    void Step();
    void Update(float dt);
    void ProcessInput(const toy::InputState& input);
    void PlaceEnemy();
    void RemoveEnemy();
    toy::kit::Character& TargetBody() const { return *target; }
    void MoveTarget(Vector3 p) { TargetBody().SetPosition(p); }
    Vector3 TargetPosition() const { return TargetBody().GetPosition(); }
    bool HasTarget() const { return present; }
    void SetTargetPresent(bool value);
    void Pin(std::string id);
    void SetAgent(bool enabled) { autoAgent = enabled; }
    auto InspectSelf() const { return actor->GetBehavior()->InspectSelf(); }
    const auto& Console() const { return console.Lines(); }
    void Request(rt::Operation op, const std::string& state);
    void UpdateDraft(const BehaviorDraft& edits);
    bool Reload();
    std::optional<rt::LeapProgress> Leap() const;

    std::optional<rt::CastProgress> Cast() const;

    std::optional<rt::DodgeProgress> Dodge() const;

    std::optional<rt::MoveToRequest> Destination() const;
    void SimulateHit(Vector3 from);

    void CancelSample(rt::ActionHandle handle) { lab.cancel = handle; }
    void QueueSample(std::string id) { lab.pending.push_back(std::move(id)); }
    const rt::ActionController& Actions() const { return actor->Actions(); }

    // プレビュー中の視点やキャラクターの操作を受け付け、実行中の状態を確認できるようにする。
    void Controls(bool& top);
};
} // namespace character_designer
