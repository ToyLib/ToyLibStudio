#pragma once
#include "PreviewActions.h"
#include "KitEvent/EventDocument.h"
#include "Project.h"
#include "KitCharacter/PatrolRoute.h"
#include "KitScene/SceneLayoutDesc.h"
#include "Physics/ColliderFlags.h"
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
    toy::SimulationMode mode = toy::SimulationMode::Running;
    toy::CameraManager& cameras;
    toy::CameraHandle previous;
    std::unique_ptr<toy::kit::Character> target, enemy;
    toy::kit::LuaLog console;
    bool autoAgent = true;
    std::string pinned;
    ActionLab lab;
    std::shared_ptr<toy::kit::EventBus> bus = std::make_shared<toy::kit::EventBus>();
    std::unique_ptr<rt::CharacterRuntime> actor;
    std::string single, previousState;
    bool stepped = false, present = true;
    std::string selected, reloadStatus;
    rt::StateGraph definition;
    rt::CharacterRegistry registry;
    bool hasScripts = false, sampleRoute = false;
    std::vector<std::string> ids;
    std::vector<std::string> history;
    int operation = 0;
public:
    PreviewLog log;
    std::string lastAction;
    // 編集中のキャラクターを動かすため、プロジェクトの定義を使ってプレビュー用の実行環境を構築する。
    RuntimePreview(toy::Application& app, const Project& project, const CharacterDesc& c,
                   rt::StateGraph draft, const CharacterDesc& other, Vector3 position, std::string action = {}, bool actionLab = false,
                   const BehaviorDraft* edits = nullptr, std::string motionKey = {})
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
        registry = rt::CharacterRegistry::ForProject(project.game, c);
        if (edits)
        {
            edits->Apply(registry);
        }
        // 相手は操作や自律行動を持たない。ロックオンを切っても近接攻撃は当たる。
        auto desc = MakeCharacterCreateInfo(other);
        desc.enableAttackCollider = false;
        desc.colliderFlags = c.role == CharacterRole::Player
            ? toy::C_FOOT | toy::C_HURTBOX | toy::C_ENEMY_TEAM
            : toy::C_FOOT | toy::C_BODY | toy::C_PLAYER_TEAM;
        const int idle = other.role == CharacterRole::Player ? other.ResolvePlayerMotions().idle : other.motions.idle;
        target = std::make_unique<toy::kit::Character>(&app, desc);
        target->BindStatus(registry.status);
        target->SetPosition(position);
        target->PlayAnimation(idle);
        if (c.role == CharacterRole::Companion)
        {
            desc.colliderFlags = toy::C_FOOT | toy::C_ENEMY_TEAM | toy::C_HURTBOX;
            enemy = std::make_unique<toy::kit::Character>(&app, desc);
            enemy->PlayAnimation(idle);
            RemoveEnemy();
        }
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
                bool enabled = false;
                Trial(std::string name, bool input, bool move) : id(std::move(name)), needsInput(input), walk(move) {}
                void Lifecycle(rt::BehaviorContext& ctx, rt::Phase phase) override
                {
                    if (phase == rt::Phase::Enter && !needsInput && !walk)
                    {
                        if (id == "ToyKit.PlayMotion")
                            ctx.Request(id, rt::MotionRequest{.name = motion});
                        else if (!lightName.empty())
                            ctx.Request(id, nullptr, {}, rt::LightSwitch{lightName, enabled});
                        else
                            ctx.Request(id);
                    }
                }
                void Tick(rt::BehaviorContext& ctx, float) override
                {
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
            if (single == "ToyKit.PlayMotion")
            {
                previewAction.motion = motionKey.empty() ? "idle" : motionKey;
            }
            if (single == "ToyKit.SetLight")
            {
                if (c.appearance.lights.empty()) throw std::runtime_error(Tr("Add a light in Appearance."));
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
                if (it == registry.behaviors.end() ||
                    std::ranges::find(it->second.requiredActions, single) == it->second.requiredActions.end())
                {
                    continue;
                }
                const auto& schema = registry.StateParameters(row);
                if (registry.StandardSchemas().contains(schema.parameterSchema) ||
                    schema.parameterSchema == "ToyKit.Preset.TimedFlee" ||
                    schema.parameterSchema == "ToyKit.Preset.FollowLeader")
                {
                    trial.parameterSchema = schema.parameterSchema;
                    trial.parameters = schema.Resolve(row.parameters);
                    std::erase_if(trial.parameters, [&](const auto& item) { return !schema.defaults.contains(item.first); });
                }
                break;
            }
            draft = {registry.GraphId(c), "Trial", {std::move(trial)}, {}, draft.agent};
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
            return state.behavior == "ToyKit.Patrol" || (it != registry.behaviors.end() &&
                it->second.parameterSchema == "ToyKit.Preset.Patrol");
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
            const auto player = c.ResolvePlayerMotions();
            const bool controlled = c.role == CharacterRole::Player;
            registry.services["Patrol"] = toy::kit::MakePatrolAction(layout, "Preview", 2.f,
                controlled ? player.run : c.motions.wander, controlled ? player.idle : c.motions.idle);
        }
        registry.console = &console;
        BindPreviewActions(registry);
        registry.onResult = [this](const std::string& id, rt::ActionResult result, const char* reason) {
            const bool simulated = result == rt::ActionResult::Started && registry.catalogActions.contains(id);
            const auto label = simulated ? Tr("Issued only") : result == rt::ActionResult::Started ? Tr("Started") :
                               result == rt::ActionResult::Rejected ? Tr("Rejected") : Tr("Unavailable");
            lastAction = actor ? actor->Machine().Current() + " / " : "";
            lastAction += id + "  /  " + label;
            if (auto it = registry.actions.find(id); it != registry.actions.end() && !it->second.Executable())
            {
                lastAction += Tr(" (requires ") + it->second.service + ")";
            }
            else if (reason && *reason)
            {
                lastAction += std::string(" (") + reason + ")";
            }
            log.Record(lastAction, simulated ? PreviewLog::Kind::Simulated :
                result == rt::ActionResult::Started ? PreviewLog::Kind::Started : PreviewLog::Kind::Error, id);
        };
        actor = std::make_unique<rt::CharacterRuntime>(&app, c, toy::kit::AgentPlacement{}, target.get(),
                                                       registry, &draft);
        bus->Registry() = project.CurrentEvents();
        actor->AttachEventBus(bus);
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
        log.time += dt;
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
        enemy->BindStatus(registry.status);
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
            registry.behaviors[id] = spec;
        }
    }
    bool Reload()
    {
        try
        {
            actor->ReloadScripts(registry, definition);
            reloadStatus = "Lua reloaded";
            return true;
        }
        catch (const std::exception& e)
        {
            reloadStatus = std::string(Tr("Keeping the previous version  ")) + e.what();
            return false;
        }
    }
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
        for (const auto& [handle, execution] : Actions().Active())
        {
            auto* run = dynamic_cast<SimulatedAction*>(execution.instance.get());
            if (!run) continue;
            ImGui::PushID(execution.instance.get());
            ImGui::Text("%s  %s", execution.run.id.c_str(), Tr("Issued only"));
            if (run->estimated) ImGui::Text(Tr("Estimated remaining: %.2f s"), run->remaining);
            if (ImGui::SmallButton(Label("Complete manually"))) run->decision = rt::ActionStatus::Completed;
            ImGui::SameLine();
            if (ImGui::SmallButton(Label("Cancel"))) run->decision = rt::ActionStatus::Cancelled;
            ImGui::PopID();
        }
        lab.Draw(Actions());
        if (ImGui::TreeNode(Label("Recent actions")))
        {
            for (auto i = log.rows.rbegin(); i != log.rows.rend(); ++i)
            {
                const auto color = i->kind == PreviewLog::Kind::Simulated ? ImVec4(1,.8f,.3f,1) :
                    i->kind == PreviewLog::Kind::Error ? ImVec4(1,.4f,.4f,1) : ImVec4(.4f,1,.7f,1);
                ImGui::TextColored(color,"%.2f  %s  x%u", i->time, i->message.c_str(), i->count);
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
