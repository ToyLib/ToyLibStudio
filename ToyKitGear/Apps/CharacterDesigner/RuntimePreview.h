#pragma once
#include "KitScene/EnvironmentDesc.h"
#include "KitUI/HUD/ActorHud.h"
#include "KitScene/SceneCharacters.h"
#include "KitEvent/EventDocument.h"
#include "Project.h"
#include "KitCharacter/Behavior/PatrolRoute.h"
#include "KitScene/SceneLayoutDesc.h"
#include "Physics/ColliderFlags.h"
#include "Physics/ColliderComponent.h"
#include "StateGraphView.h"
#include "ActionInspector.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitScript/LuaEngine.h"
#include "Engine/Core/Application.h"
#include "Camera/CameraManager.h"
#include "Asset/AssetManager.h"
#include "Asset/Geometry/Mesh.h"
#include "GearUI/EditorUI.h"
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace character_designer {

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
                   const toy::kit::CharacterRendering& rendering = {})
        : cameras(*app.GetCameraManager()), previous(cameras.ActiveHandle()), single(std::move(action))
    {
        using namespace toy::kit::character;
        auto checkClips = [&](const CharacterDesc& data) {
            auto* assets = app.GetAssetManager();
            const auto [mount, path] = assets->SplitPath(data.model);
            const auto mesh = assets->GetMesh(mount, path);
            if (!mesh)
            {
                throw std::runtime_error(Tr("Cannot load the model. ") + data.model);
            }
            if (const auto issue = MotionIssue(data, mesh->GetAnimationClips().size()); !issue.empty())
            {
                throw std::runtime_error(data.model + "  " + issue);
            }
        };
        checkClips(c);
        if (&other != &c)
        {
            checkClips(other);
        }
        resolver = rt::CharacterResolver::ForProject(project.Paths(), c);
        auto& registry = resolver.registry;
        if (edits)
        {
            edits->Apply(registry);
        }
        // 相手は操作や自律行動を持たない。ロックオンを切っても近接攻撃は当たる。
        auto desc = MakeCharacterCreateInfo(other);
        desc.hitboxes.clear();
        desc.windows.clear();
        const auto singleHeal = std::ranges::find(c.actions, single, toy::kit::ActionId);
        const bool healing = singleHeal != c.actions.end() && std::holds_alternative<toy::kit::CombatHealDesc>(*singleHeal);
        desc.colliderFlags = c.role == CharacterRole::Player && !healing
            ? toy::C_FOOT | toy::C_BODY | toy::C_ENEMY_TEAM
            : toy::C_FOOT | toy::C_BODY | toy::C_PLAYER_TEAM;
        const int idle = other.ResolveMotions().idle;
        target = std::make_unique<toy::kit::Character>(&app, desc);
        target->BindStatus(registry.status);
        if (healing && target->GetStatus())
        {
            target->SetInt("hp", std::max(1, target->GetStatus()->maxHp / 2));
        }
        target->SetPosition(position);
        target->PlayAnimation(idle);
        if (c.role == CharacterRole::Companion)
        {
            desc.colliderFlags = toy::C_FOOT | toy::C_ENEMY_TEAM | toy::C_BODY;
            enemy = std::make_unique<toy::kit::Character>(&app, desc);
            enemy->PlayAnimation(idle);
            RemoveEnemy();
        }
        lab.destination = destination;
        lab.direction = direction;
        if (actionLab)
        {
            lab.Install(c, registry, draft);
        }
        else if (!single.empty())
        {
            // 選択したアクションを試すため、入力の要否に応じて要求のタイミングを切り替える。
            struct Trial final : rt::Behavior
            {
                std::string id;
                bool needsInput, walk;
                std::string lightName, motion;
                std::optional<rt::MoveToRequest> goal;
                std::optional<rt::DodgeRequest> dodge;
                ActionLab* trialLab{};
                bool waitForGround{};
                bool healing{};
                bool enabled{};
                Trial(std::string name, bool input, bool move) : id(std::move(name)), needsInput(input), walk(move) {}
                void Lifecycle(rt::BehaviorContext& ctx, rt::Phase phase) override
                {
                    if (phase == rt::Phase::Enter && !needsInput && !walk && !goal && !dodge && !waitForGround)
                    {
                        if (healing && ctx.body.GetStatus())
                        {
                            ctx.body.SetInt("hp", std::max(1, ctx.body.GetStatus()->maxHp / 2));
                        }
                        if (!motion.empty())
                        {
                            ctx.Request(id, rt::MotionRequest{.name = motion});
                        }
                        else if (!lightName.empty())
                        {
                            ctx.Request(id, nullptr, {}, rt::LightSwitch{lightName, enabled});
                        }
                        else
                        {
                            ctx.Request(id);
                        }
                    }
                }
                void Tick(rt::BehaviorContext& ctx, float) override
                {
                    // プレビュー生成直後はまだ物理の接地判定が終わっていない。
                    if (waitForGround && ctx.body.IsGrounded())
                    {
                        ctx.Request(id);
                        waitForGround = false;
                    }
                    if (trialLab && trialLab->cancel)
                    {
                        ctx.Cancel(std::exchange(trialLab->cancel, 0));
                    }
                    if (dodge && ctx.body.IsGrounded())
                    {
                        ctx.Request(id, nullptr, {}, {}, {}, {}, dodge);
                        dodge.reset();
                    }
                    if (goal && ctx.body.IsGrounded())
                    {
                        ctx.Request(id, nullptr, {}, {}, {}, goal);
                        goal.reset();
                    }
                    if (walk)
                    {
                        ctx.Request(id, nullptr, {2,0,2});
                    }
                }
                void Input(rt::BehaviorContext& ctx, const toy::InputState& input) override
                {
                    if (needsInput)
                    {
                        ctx.Request(id, &input);
                    }
                }
            };
            Trial previewAction(single, registry.actions.at(single).requiresInput, registry.actions.at(single).walkOffset);
            previewAction.healing = healing;
            const auto& spec = registry.actions.at(single);
            if (ActionLab::SupportsTrial(spec))
            {
                lab.singleCancelable = single;
                previewAction.trialLab = &lab;
                previewAction.waitForGround = ActionLab::GroundTrial(spec);
            }
            if (registry.actions.at(single).argument == rt::ActionArgument::Dodge)
            {
                previewAction.dodge = direction;
            }
            if (registry.actions.at(single).argument == rt::ActionArgument::MoveTo)
            {
                previewAction.goal = destination;
                lab.lastDestination = destination;
            }
            if (registry.actions.at(single).argument == rt::ActionArgument::Motion)
            {
                previewAction.motion = motionKey.empty() ? "idle" : motionKey;
            }
            if (registry.actions.at(single).argument == rt::ActionArgument::Light)
            {
                if (c.appearance.lights.empty())
                {
                    throw std::runtime_error(Tr("Add a light in Appearance."));
                }
                const auto& light = c.appearance.lights.front().light;
                previewAction.lightName = light.name;
                previewAction.enabled = !light.enabled;
            }
            registry.behaviors["Preview.Single"] = {{single}, [previewAction](const auto&) {
                return std::make_unique<Trial>(previewAction);
            }};
            // Use the first listed owner, matching the order shown next to Try.
            StateDefinition trial{"Trial", "Preview.Single", {}, {}};
            for (const auto& row : draft.states)
            {
                auto it = registry.behaviors.find(row.behavior);
                if (it == registry.behaviors.end())
                {
                    continue;
                }
                const auto resolved = it->second.ResolveActions(row.actionBindings);
                if (std::ranges::find(resolved.ids, single) == resolved.ids.end())
                {
                    continue;
                }
                const auto& schema = registry.StateParameters(row);
                if (registry.StandardSchemas().contains(schema.parameterSchema) ||
                    schema.parameterSchema == "ToyKit.Preset.TimedFlee" ||
                    schema.parameterSchema == "ToyKit.Preset.ThreatenAndFlee" ||
                    schema.parameterSchema == "ToyKit.Preset.WanderAndFlee" ||
                    schema.UsesLeaderDistances())
                {
                    trial.parameterSchema = schema.parameterSchema;
                    trial.parameters = schema.Resolve(row.parameters);
                    std::erase_if(trial.parameters, [&](const auto& item) { return !schema.defaults.contains(item.first); });
                }
                break;
            }
            draft = {registry.GraphId(c), "Trial", {std::move(trial)}, {}, draft.agent};
        }
        // 地上移動の試行にだけ支持面を用意し、通常の試行には影響させない。
        const auto users = registry.CollectActionUsers(draft);
        if (std::ranges::any_of(users, [&](const auto& entry)
        {
            const auto it = registry.actions.find(entry.first);
            return it != registry.actions.end() && (it->second.argument == rt::ActionArgument::MoveTo ||
                                                   ActionLab::GroundTrial(it->second) ||
                                                   it->second.argument == rt::ActionArgument::Dodge);
        }))
        {
            mPreviewFloor = std::make_unique<toy::Actor>(&app);
            auto* floor = mPreviewFloor->CreateComponent<toy::ColliderComponent>();
            floor->SetFlags(toy::C_GROUND);
            floor->GetBoundingVolume()->ComputeBoundingVolume(Vector3(-50, -1, -50), Vector3(50, 0, 50));
            mPreviewFloor->ComputeWorldTransform();
        }
        definition = draft;
        for (const auto& s : draft.states)
        {
            ids.push_back(s.id);
            if (s.implementation == "Lua")
            {
                hasScripts = true;
            }
        }
        selected = draft.initial;
        sampleRoute = std::ranges::any_of(draft.states, [&](const auto& state) {
            auto it = registry.behaviors.find(state.behavior);
            return it != registry.behaviors.end() &&
                (it->second.parameterSchema == "ToyKit.Preset.Patrol" ||
                 it->second.parameterSchema == "ToyKit.Preset.PatrolOrWatch");
        });
        if (sampleRoute)
        {
            toy::kit::SceneLayoutDesc layout;
            for (float x : {-3.f, 3.f})
            {
                toy::kit::MarkerDesc point;
                point.group = "Preview";
                point.position = Vector3(x, 0, 0);
                point.wait = .5f;
                layout.markers.push_back(point);
            }
            const auto player = c.ResolveMotions();
            const bool controlled = c.role == CharacterRole::Player;
            registry.services["Patrol"] = toy::kit::MakePatrolAction(layout, "Preview", 2.f,
                controlled ? player.run : player.wander, player.idle);
        }
        registry.console = &console;
        registry.onResult = [this](const std::string& id, rt::ActionResult result, const char* reason) {
            const auto label = result == rt::ActionResult::Started ? Tr("Started") :
                               result == rt::ActionResult::Rejected ? Tr("Rejected") : Tr("Unavailable");
            lastAction = actor ? actor->Machine().Current() + " / " : "";
            lastAction += id + "  /  " + label;
            if (auto it = resolver.registry.actions.find(id); it != resolver.registry.actions.end() && !it->second.Executable())
            {
                lastAction += Tr(" (requires ") + it->second.service + ")";
            }
            else if (*reason)
            {
                lastAction += std::string(" (") + reason + ")";
            }
            if (actions.empty() || actions.back() != lastAction)
            {
                if (actions.size() == 6)
                {
                    actions.erase(actions.begin());
                }
                actions.push_back(lastAction);
            }
        };
        actor = std::make_unique<rt::CharacterRuntime>(&app, ResolveCharacter(resolver, c, &draft), toy::kit::AgentPlacement{}, target.get());
        rendering.Apply(Body());
        rendering.Apply(*target);
        if (enemy)
        {
            rendering.Apply(*enemy);
        }
        mActorHud.SetNameBoards(hud.nameBoards, {});
        mActorHud.SetLockOnMarkers(hud.lockOnMarkers, *app.GetAssetManager());
        mActorHud.SetLockOnObserver(&Body());
        mActorHud.Track(*target, desc.nameBoard);
        if (enemy)
        {
            mActorHud.Track(*enemy, desc.nameBoard);
        }
        mActorHud.Track(Body(), MakeCharacterCreateInfo(c).nameBoard);
        bus->Registry() = project.CurrentEvents();
        actor->AttachEventBus(bus);
        toy::kit::BindDamageEvents(Body(), c.role, bus);
        toy::kit::BindDamageEvents(*target, other.role, bus);
        if (enemy)
        {
            toy::kit::BindDamageEvents(*enemy, CharacterRole::Enemy, bus);
        }
        Body().SetPositionBoundsXZ(Vector3(-48,0,-48), Vector3(48,0,48));
    }
    ~RuntimePreview()
    {
        actor->Stop();
        cameras.Activate(previous);
        Body().SetCollisionEnabled(false);
        target->SetCollisionEnabled(false);
        if (enemy)
        {
            enemy->SetCollisionEnabled(false);
        }
    }
    toy::kit::Character& Body() const { return actor->GetBody(); }
    float AttackRange() const { return actor->AttackRange(); }
    const auto& Machine() const { return actor->Machine(); }
    toy::SimulationMode Mode() const { return mode; }
    void SetPaused(bool paused) { mode = paused ? toy::SimulationMode::Paused : toy::SimulationMode::Running; }
    void Step()
    {
        if (mode == toy::SimulationMode::Paused)
        {
            mode = toy::SimulationMode::Step;
        }
    }
    void Update(float dt)
    {
        mActorHud.Update();
        if (mode == toy::SimulationMode::Paused)
        {
            return;
        }
        if (mode == toy::SimulationMode::Step)
        {
            dt = toy::SimulationStepSeconds;
            SetPaused(true);
        }
        stepped = false;
        auto from = Machine().Current();
        // 攻撃中は敵の Behavior が更新されないため、攻撃の中断を先に処理する。
        if (lab.cancel)
        {
            const auto& active = Actions().Active();
            const auto it = active.find(lab.cancel);
            if (it != active.end())
            {
                const auto& spec = Actions().actions.at(it->second.run.id);
                if (ActionLab::SupportsTrial(spec) && spec.argument != rt::ActionArgument::Guard)
                {
                    actor->CancelAction(std::exchange(lab.cancel, 0));
                }
            }
        }
        actor->Advance(dt, autoAgent && pinned.empty());
        bus->Dispatch();
        if (from != Machine().Current())
        {
            previousState = from;
            if (history.size() == 12)
            {
                history.erase(history.begin());
            }
            history.push_back(from + " -> " + Machine().Current() + "  /  " + actor->Reason());
        }
    }
    void ProcessInput(const toy::InputState& input)
    {
        if (Mode() == toy::SimulationMode::Paused)
        {
            return;
        }
        if (Mode() == toy::SimulationMode::Step && std::exchange(stepped, true))
        {
            return;
        }
        actor->ProcessInput(input);
    }
    void PlaceEnemy()
    {
        enemy->BindStatus(resolver.registry.status);
        enemy->SetPosition(Body().GetPosition() + Body().GetForward() * 6.f);
        enemy->SetCollisionEnabled(true);
        enemy->SetVisible(true);
    }
    void RemoveEnemy()
    {
        enemy->SetCollisionEnabled(false);
        enemy->SetVisible(false);
        if (actor)
        {
            actor->SetTarget(nullptr);
        }
    }
    toy::kit::Character& TargetBody() const { return *target; }
    void MoveTarget(Vector3 p) { TargetBody().SetPosition(p); }
    Vector3 TargetPosition() const { return TargetBody().GetPosition(); }
    bool HasTarget() const { return present; }
    void SetTargetPresent(bool value)
    {
        present = value;
        if (enemy)
        {
            actor->SetLeader(present ? target.get() : nullptr);
        }
        else
        {
            actor->SetTarget(present ? target.get() : nullptr);
        }
        target->SetVisible(present);
        target->SetCollisionEnabled(present);
    }
    void Pin(std::string id)
    {
        pinned = std::move(id);
        if (!pinned.empty() && pinned != Machine().Current())
        {
            actor->Request({rt::Operation::Reset, pinned, "Pin"});
        }
    }
    void SetAgent(bool enabled) { autoAgent = enabled; }
    auto InspectSelf() const { return actor->GetBehavior()->InspectSelf(); }
    const auto& Console() const { return console.Lines(); }
    void Request(rt::Operation op, const std::string& state)
    {
        if (!pinned.empty())
        {
            return;
        }
        actor->Request({op, state, "Preview"});
    }
    void UpdateDraft(const BehaviorDraft& edits)
    {
        for (const auto& [id, spec] : edits.scripts)
        {
            resolver.registry.behaviors[id] = spec;
        }
    }
    bool Reload()
    {
        try
        {
            resolver.Definitions().Clear();
            actor->ReloadScripts(ResolveScripts(resolver, definition, actor->DefinitionId()));
            reloadStatus = "Lua reloaded";
            return true;
        }
        catch (const std::exception& e)
        {
            reloadStatus = std::string(Tr("Keeping the previous version  ")) + e.what();
            return false;
        }
    }
    std::optional<rt::LeapProgress> Leap() const
    {
        for (const auto& [handle, exec] : Actions().Active())
        {
            if (const auto progress = rt::InspectLeap(*exec.instance))
            {
                return progress;
            }
        }
        return {};
    }

    std::optional<rt::CastProgress> Cast() const
    {
        for (const auto& [handle, exec] : Actions().Active())
        {
            if (const auto progress = rt::InspectCast(*exec.instance))
            {
                return progress;
            }
        }
        return {};
    }

    std::optional<rt::DodgeProgress> Dodge() const
    {
        for (const auto& [handle, exec] : Actions().Active())
        {
            if (const auto progress = rt::InspectDodge(*exec.instance))
            {
                return progress;
            }
        }
        return std::nullopt;
    }

    std::optional<rt::MoveToRequest> Destination() const
    {
        if (lab.enabled && Actions().Active().empty())
        {
            return lab.destination;
        }
        return lab.lastDestination;
    }
    void SimulateHit(Vector3 from)
    {
        auto& body = Body();
        for (auto* part : body.Hurtboxes())
        {
            if (!part->GetEnabled())
            {
                continue;
            }
            toy::Actor source(part->GetOwner()->GetApp());
            source.SetPosition(body.GetPosition() + from);
            auto* box = source.CreateComponent<toy::ColliderComponent>();
            box->SetFlags(toy::C_HITBOX);
            box->SetHitParameters({{"damage", 20}});
            source.ComputeWorldTransform();
            body.ReceiveColliderHit(*part, *box);
            return;
        }
    }

    void CancelSample(rt::ActionHandle handle) { lab.cancel = handle; }
    void QueueSample(std::string id) { lab.pending.push_back(std::move(id)); }
    const rt::ActionController& Actions() const { return actor->Actions(); }

    // プレビュー中の視点やキャラクターの操作を受け付け、実行中の状態を確認できるようにする。
    void Controls(bool& top)
    {
        const bool paused = mode != toy::SimulationMode::Running;
        if (ImGui::Button(paused ? Label("Resume") : Label("Pause")))
        {
            SetPaused(!paused);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!paused);
        if (ImGui::Button(Label("Step")))
        {
            Step();
        }
        ImGui::EndDisabled();
        if (sampleRoute)
        {
            ImGui::TextDisabled("%s", Tr("Patrol preview: X -3 m / +3 m"));
        }
        ImGui::SameLine();
        ImGui::Checkbox(Label("Top view"), &top);
        ImGui::Text(Tr("State   %s   %.2f s"), Machine().Current().c_str(), Machine().Elapsed());
        ImGui::TextWrapped(Tr("Reason   %s"), actor->Reason().c_str());
        ImGui::Text(Tr("Resume   %s"), Machine().Depth() > 1 ? Machine().ReturnTo().c_str() : "-");
        ImGui::TextWrapped(Tr("Action   %s"), lastAction.empty() ? "-" : lastAction.c_str());
        if (auto error = actor->GetBehavior()->Diagnostic(); !error.empty())
        {
            ImGui::TextWrapped("%s", error.c_str());
        }
        lab.Draw(Actions());
        for (const auto& [handle, exec] : Actions().Active())
        {
            if (const auto area = rt::InspectArea(*exec.instance))
            {
                ImGui::Text(Tr("Area XZ %.2f, %.2f / radius %.2f"), area->center.x, area->center.z, area->radius);
            }
        }
        if (const auto leap = Leap())
        {
            const auto delta = Body().GetPosition() - leap->origin;
            ImGui::Text(Tr("Leap distance %.2f m / planned %.2f m (before walls)"),
                        std::hypot(delta.x, delta.z), (leap->destination - leap->origin).Length());
        }
        if (const auto cast = Cast())
        {
            ImGui::TextUnformatted(Tr(cast->phase == rt::CastPhase::Charging ? "Cast charging" :
                                      cast->phase == rt::CastPhase::Firing ? "Cast firing" : "Cast recovery"));
            if (cast->waves)
            {
                ImGui::Text(Tr("Cast waves %d / %d"), cast->emitted, cast->waves);
            }
            ImGui::Text(Tr(cast->normalized ? "Motion %.1f%%" : "Elapsed %.2fs"),
                        cast->normalized ? cast->time * 100.f : cast->time);
            if (cast->emitted < cast->waves)
            {
                ImGui::Text(Tr(cast->normalized ? "Next wave %.1f%%" : "Next wave %.2fs"),
                            cast->normalized ? cast->next * 100.f : cast->next);
            }
        }
        if (const auto guard = Body().InspectGuard())
        {
            ImGui::TextUnformatted(guard->ready ? Tr("Guard ready") : Tr("Guard startup"));
            if (guard->lastGuarded)
            {
                ImGui::Text(Tr("Last guard %d -> %d"), guard->lastGuarded->incoming, guard->lastGuarded->reduced);
            }
            if (ImGui::Button(Label("Front hit")))
            {
                SimulateHit(guard->forward);
            }
            ImGui::SameLine();
            if (ImGui::Button(Label("Rear hit")))
            {
                SimulateHit(guard->forward * -1.f);
            }
        }
        if (const auto dodge = Dodge())
        {
            const auto delta = Body().GetPosition() - dodge->origin;
            ImGui::Text(Tr("Dodge distance %.2f / %.2f"), std::hypot(delta.x, delta.z),
                        (dodge->destination - dodge->origin).Length());
            ImGui::TextUnformatted(dodge->recovering ? Tr("Dodge recovery") :
                                   dodge->protectedNow ? Tr("Dodge invulnerability") : Tr("Dodging"));
        }
        else if (const auto goal = Destination())
        {
            const auto position = Body().GetPosition();
            const float distance = std::hypot(position.x - goal->x, position.z - goal->z);
            ImGui::Text(Tr("Distance remaining %.2f"), std::max(0.f, distance - goal->stopDistance));
        }
        if (ImGui::TreeNode(Label("Recent actions")))
        {
            for (auto i = actions.rbegin(); i != actions.rend(); ++i)
            {
                ImGui::TextUnformatted(i->c_str());
            }
            ImGui::TreePop();
        }
        if (enemy)
        {
            if (ImGui::Button(Label("Place enemy in front")))
            {
                PlaceEnemy();
            }
            if (toy::kit::gear::editor::DangerButton(Label("Remove enemy")))
            {
                RemoveEnemy();
            }
        }
        if (ImGui::Checkbox(enemy ? Label("Leader present") : Label("Target present"), &present))
        {
            SetTargetPresent(present);
        }
        if (present)
        {
            auto p = TargetPosition();
            float pos[] = {p.x, p.z};
            if (ImGui::DragFloat2(enemy ? Label("Leader XZ") : Label("Target XZ"), pos, .1f, -48.f, 48.f))
            {
                MoveTarget(Vector3(pos[0], 0, pos[1]));
            }
        }
        if (hasScripts && ImGui::Button(Label("Reload Lua")))
        {
            Reload();
        }
        if (!reloadStatus.empty())
        {
            ImGui::TextWrapped("%s", reloadStatus.c_str());
        }
        if (lab.enabled || !single.empty())
        {
            return;
        }
        if (hasScripts && ImGui::CollapsingHeader(Label("Lua Inspector")))
        {
            ImGui::SeparatorText("self");
            for (const auto& field : InspectSelf())
            {
                ImGui::TextWrapped("%s", field.c_str());
            }
            ImGui::SeparatorText("print");
            if (ImGui::SmallButton(Label("Clear console")))
            {
                console.Clear();
            }
            ImGui::BeginChild("console", {0,120}, ImGuiChildFlags_Borders);
            for (const auto& line : Console())
            {
                ImGui::TextWrapped("%s", line.c_str());
            }
            ImGui::EndChild();
        }
        ImGui::SeparatorText(Tr("State machine"));
        ImGui::BeginDisabled(!pinned.empty());
        ImGui::Checkbox(Label("Auto Agent"), &autoAgent);
        ImGui::EndDisabled();
        if (ImGui::BeginCombo(Label("Pin state"), pinned.empty() ? Tr("Off") : pinned.c_str()))
        {
            if (ImGui::Selectable(Label("Off"), pinned.empty()))
            {
                Pin({});
            }
            for (const auto& id : ids)
            {
                if (ImGui::Selectable(id.c_str(), pinned == id))
                {
                    Pin(id);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::TextWrapped("%s", Tr("Locking to another state discards the return target on Reset. Transitions stop while locked."));
        std::string stack;
        for (const auto& id : Machine().Stack())
        {
            stack += (stack.empty() ? "" : " > ") + id;
        }
        ImGui::TextWrapped(Tr("Stack   %s"), stack.c_str());
        if (ImGui::CollapsingHeader(Label("Live State Graph")))
        {
            DrawGraph(definition, Machine().Current(), previousState, actor->Reason());
        }
        ImGui::SeparatorText(Tr("Manual Transition"));
        ImGui::TextDisabled("%s", Tr("Runs once on the next update. Not saved in the graph."));
        ImGui::BeginDisabled(!pinned.empty());
        ImGui::Combo(Label("Operation"), &operation, toy::kit::gear::Items("Change\0Push\0Pop\0Reset##State\0"));
        const bool pop = operation == int(rt::Operation::Pop);
        if (!pop && ImGui::BeginCombo(Label("To"), selected.c_str()))
        {
            for (const auto& id : ids)
            {
                if (ImGui::Selectable(id.c_str(), selected == id))
                {
                    selected = id;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::BeginDisabled(pop ? Machine().Depth() == 1 : selected == Machine().Current() && operation != 3);
        if (ImGui::Button(Label("Queue transition")))
        {
            Request(rt::Operation(operation), pop ? "" : selected);
        }
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        ImGui::SeparatorText(Tr("Transition history"));
        for (auto i = history.rbegin(); i != history.rend(); ++i)
        {
            ImGui::TextWrapped("%s", i->c_str());
        }
    }
};
} // namespace character_designer
