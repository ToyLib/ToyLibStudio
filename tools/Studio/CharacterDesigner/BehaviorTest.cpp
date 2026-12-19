#include "BehaviorTest.h"
#include "KitScript/LuaBehavior.h"
#include "Physics/ColliderFlags.h"
#include "KitCharacter/Behavior/CombatBehavior.h"
#include "KitBehavior/FleeBehavior.h"
#include "KitBehavior/ChaseBehavior.h"
#include "KitGameplay/MovementUtil.h"
#include <imgui.h>
#include <algorithm>

namespace character_designer {

BehaviorTest::BehaviorTest(toy::Application& app, const toy::kit::character::CharacterData& c,
                           Vector3 position,
                           const toy::kit::character::CharacterData& target)
{
    mMachine = c.behavior.machine.has_value();
    auto body = toy::kit::character::MakeCharacterDesc(target);
    body.colliderFlags = toy::C_FOOT | toy::C_BODY | toy::C_PLAYER_TEAM;
    body.enableAttackCollider = false;
    mTarget = std::make_unique<toy::kit::Character>(&app, body);
    mTarget->PlayAnimation(target.role == toy::kit::character::CharacterRole::Player
                           ? target.player.motions.idle : target.motions.idle);
    MoveTarget(position);

    if (c.role == toy::kit::character::CharacterRole::NPC)
    {
        mNPC = toy::kit::character::CreateNPC(c, &app, Vector3::Zero, mTarget.get(), true);
        if (mMachine)
            for (const auto& state : c.behavior.machine->states)
                mStates.push_back({state.id, state.behavior, state.script,
                    dynamic_cast<toy::kit::LuaBehavior*>(States()->FindBehavior(state.id))});
    }
    else
    {
        if (c.role == toy::kit::character::CharacterRole::Companion)
        {
            mFighter = toy::kit::character::CreateCompanion(c, &app, Vector3::Zero, *mTarget);
            body.colliderFlags = toy::C_FOOT | toy::C_ENEMY_TEAM | toy::C_HURTBOX;
            body.maxHp = 100;
            body.displayName.clear();
            mDummy = std::make_unique<toy::kit::Character>(&app, body);
            mDummy->PlayAnimation(target.motions.idle);
            mDummy->SetCollisionEnabled(false);
            mDummy->SetVisible(false);
        }
        else mFighter = toy::kit::character::CreateEnemy(c, &app, Vector3::Zero, mTarget.get());
        mFighter->GetBody().OnAttackHit().Connect([this](const toy::kit::AttackHitEvent& e) {
            if (e.damage > 0) ++mHits;
        });
    }
    Body().SetPositionBoundsXZ(Vector3(-48, 0, -48), Vector3(48, 0, 48));
}

BehaviorTest::~BehaviorTest()
{
    if (mNPC) mNPC->Stop();
    // Actor はフレーム末尾で回収されるため、再開始直後の判定から先に除外する。
    mTarget->SetCollisionEnabled(false);
    if (mDummy) mDummy->SetCollisionEnabled(false);
    Body().SetCollisionEnabled(false);
    if (mFighter) mFighter->GetBody().SetAttackColliderActive(false);
}

toy::kit::Prefab& BehaviorTest::Body() const
{
    if (mNPC) return mNPC->GetBody();
    return mFighter->GetBody();
}

void BehaviorTest::MoveTarget(Vector3 position)
{
    mTarget->SetPosition(Vector3(std::clamp(position.x, -48.f, 48.f), 0,
                                std::clamp(position.z, -48.f, 48.f)));
}

void BehaviorTest::SetTargetPresent(bool present)
{
    if (!mMachine) return;
    auto& ctx = States()->Context();
    if (present) ctx.SetTarget(mTarget->GetTargetHandle());
    else ctx.SetTarget({});
    mTarget->SetVisible(present);
    mTarget->SetCollisionEnabled(present);
}

void BehaviorTest::ReloadState(const toy::kit::character::BehaviorStateData& state, bool fileChanged)
{
    for (const auto& item : mStates)
    {
        if (!item.lua) continue;
        if (item.id == state.id) item.lua->SetParameters(state.parameters);
        else if (!fileChanged || item.file != state.script) continue;
        item.lua->ReloadNPC();
    }
}

void BehaviorTest::Update(float dt)
{
    toy::kit::FaceTowardPointXZ(*mTarget, Body().GetPosition());
    if (mNPC)
    {
        if (mAutoReload && (mPollTime += dt) >= 0.5f)
        {
            mPollTime = 0;
            if (mMachine)
            {
                for (const auto& item : mStates)
                    if (item.lua && item.lua->PreviewChanged()) item.lua->ReloadNPC();
            }
            else if (auto* script = Script(); script && script->PreviewChanged()) ReloadLua();
        }
        if (mPaused && !mStep) return;
        mNPC->Update(mStep ? 1.f / 60.f : dt);
        mStep = false;
    }
    else
    {
        // IScene の自動更新と同様に、攻撃・被弾・ノックバック中は意思決定を止める。
        auto& body = mFighter->GetBody();
        if (body.IsMovable() && !body.IsPlayingAnimationOnce()) mFighter->Update(dt);
    }
}

const char* BehaviorTest::StateName() const
{
    if (mNPC)
    {
        using namespace toy::kit;
        const auto* behavior = mNPC->GetBehavior();
        if (const auto* script = dynamic_cast<const LuaBehavior*>(behavior))
            return script->IsReady() ? "Lua" : "Lua error";
        if (const auto* chase = dynamic_cast<const ChaseBehavior*>(behavior))
            return chase->GetState() == ChaseState::Chase ? "Chase" : "Idle";
        if (const auto* wander = dynamic_cast<const CompositeBehavior<character::Routine>*>(behavior))
            return character::RoutineNames[static_cast<int>(wander->GetState())];
        using Flee = toy::kit::FleeBehavior;
        const auto* ai = dynamic_cast<const Flee*>(behavior);
        if (!ai)
        {
            for (const auto& item : mStates)
                if (item.id == States()->Current() && item.behavior != "ToyKit.Idle") return "C++";
            return "Idle";
        }
        switch (ai->GetState())
        {
            case Flee::State::Idle: return "Idle";
            case Flee::State::Flee: return "Flee";
            case Flee::State::Observe: return "Observe";
        }
        return "Unknown";
    }
    const auto& body = mFighter->GetBody();
    if (body.IsDefeated()) return "Defeated";
    using State = toy::kit::character::CombatState;
    const auto* ai = dynamic_cast<const toy::kit::character::CombatBehavior*>(mFighter->GetBehavior());
    if (!ai) return "Idle";
    if (body.IsPlayingAnimationOnce() && !AttackActive()) return "Hit reaction";
    switch (ai->GetState())
    {
        case State::Idle: return "Idle";
        case State::Wander: return "Wander";
        case State::Return: return "Return";
        case State::Alert: return "Alert";
        case State::Flee: return "Flee";
        case State::Observe: return "Observe";
        case State::Chase: return "Chase";
        case State::Attack: return "Attack";
        case State::Retreat: return "Retreat";
        case State::CombatObserve: return "Combat watch";
        case State::Strafe: return "Strafe";
    }
    return "Unknown";
}

void BehaviorTest::PlaceEnemy()
{
    if (!mDummy) return;
    mDummy->Heal(mDummy->GetMaxHp());
    mDummy->SetPosition(Body().GetPosition() + Body().GetForward() * 6.f);
    mDummy->SetVisible(true);
    mDummy->SetCollisionEnabled(true);
}

void BehaviorTest::RemoveEnemy()
{
    if (!mDummy) return;
    mDummy->SetCollisionEnabled(false);
    mDummy->SetVisible(false);
    if (auto* ai = dynamic_cast<toy::kit::character::CombatBehavior*>(mFighter->GetBehavior()))
        ai->SetTarget(nullptr);
}

toy::kit::LuaBehavior* BehaviorTest::Script() const
{
    return mNPC ? dynamic_cast<toy::kit::LuaBehavior*>(mNPC->GetBehavior()) : nullptr;
}

void BehaviorTest::ReloadLua(const std::map<std::string, float>& values)
{
    if (auto* script = Script()) script->SetParameters(values);
    ReloadLua();
}

void BehaviorTest::ReloadLua()
{
    if (auto* script = Script()) script->ReloadNPC();
}

void BehaviorTest::PlaybackControls()
{
    auto* script = Script();
    if (!script && !mMachine) return;
    if (mMachine)
    {
        auto& states = *States();
        if (ImGui::BeginCombo("Force state", std::string(states.Current()).c_str()))
        {
            for (const auto& item : mStates)
                if (ImGui::Selectable(item.id.c_str(), states.Current() == item.id))
                    states.ForceState(item.id);
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("次の更新または Step で切り替えます。必須条件が優先されます。");
        bool present = HasTarget();
        if (ImGui::Checkbox("Target present", &present)) SetTargetPresent(present);
    }
    if (ImGui::Button(mPaused ? "Resume" : (mMachine ? "Pause Agent" : "Pause Lua"))) SetPaused(!mPaused);
    ImGui::SameLine();
    ImGui::BeginDisabled(!mPaused || (!mMachine && !script->IsReady()));
    if (ImGui::Button("Step")) Step();
    ImGui::SetItemTooltip("行動と状態遷移を 1/60 秒進めます。");
    ImGui::EndDisabled();
    if (!script && std::ranges::none_of(mStates, [](const auto& item) { return item.lua; })) return;
    if (ImGui::Button(mMachine ? "Reload all Lua" : "Reload Lua"))
    {
        if (!mMachine) ReloadLua();
        for (const auto& item : mStates)
            if (item.lua) item.lua->ReloadNPC();
    }
    ImGui::SetItemTooltip("位置と遷移履歴を保ち、self を初期化します。待機中の状態は次の入場時に読み直します。");
    ImGui::SameLine();
    ImGui::Checkbox("Auto reload", &mAutoReload);
    ImGui::SetItemTooltip("停止中も Lua と require 先を約 0.5 秒ごとに確認します。");
    if (!script) return;
    if (!script->IsReady() || !script->ReloadError().empty())
    {
        ImGui::TextColored({1, .55f, .3f, 1}, "%s", script->IsReady()
            ? "再読込失敗：直前の Lua を使用中" : "Lua 停止中");
        const auto& message = script->IsReady() ? script->ReloadError() : script->LastError();
        ImGui::TextWrapped("%s", message.c_str());
    }
}

void BehaviorTest::DrawStatus()
{
    ImGui::SeparatorText("Live behavior");
    if (mMachine && mNPC)
    {
        const auto* states = mNPC->States();
        const auto current = states->Current();
        ImGui::Text("State   %.*s", static_cast<int>(current.size()), current.data());
        const auto& history = states->History();
        ImGui::Text("Previous   %s    Time   %.3f s", history.empty() ? "-" : history.back().from.c_str(),
                    states->Elapsed());
        const auto pending = states->Pending();
        ImGui::Text("Pending   %s", pending.empty() ? "-" : std::string(pending).c_str());
        for (const auto& item : mStates)
            if (item.id == current) ImGui::TextWrapped("Behavior   %s / %s", item.behavior.c_str(), StateName());
        if (!history.empty()) ImGui::TextWrapped("Reason   %s", history.back().reason.c_str());
        if (ImGui::CollapsingHeader("Transition history"))
        {
            if (history.empty()) ImGui::TextDisabled("No transitions");
            for (auto it = history.rbegin(); it != history.rend(); ++it)
                ImGui::TextWrapped("%s -> %s  (%.3f s)  %s", it->from.c_str(), it->to.c_str(),
                                   it->elapsed, it->reason.c_str());
        }
        const auto error = states->TransitionError();
        if (!error.empty()) ImGui::TextWrapped("%.*s", static_cast<int>(error.size()), error.data());
    }
    else ImGui::Text("State   %s", StateName());
    if (!HasTarget()) ImGui::TextDisabled("No target");
    else ImGui::Text("Sensor   %s    %s distance   %.2f", Body().HasSensorHit() ? "Detected" : "Clear",
                mDummy ? "Leader" : "Target", toy::kit::GetDistanceXZ(Body(), TargetPosition()));
    if (auto* script = Script())
    {
        const auto& pos = Body().GetPosition();
        ImGui::Text("X %.2f   Z %.2f   Speed %.2f", pos.x, pos.z, script->MoveSpeed());
        if (ImGui::CollapsingHeader("Lua self", ImGuiTreeNodeFlags_DefaultOpen))
        {
            for (const auto& [name, value] : script->InspectSelf())
                ImGui::TextWrapped("%s = %s", name.c_str(), value.c_str());
        }
        auto* log = script->PreviewLog();
        if (!log) return;
        ImGui::SeparatorText("Lua log");
        if (ImGui::SmallButton("Clear")) log->Clear();
        ImGui::SameLine();
        if (ImGui::SmallButton("Copy"))
        {
            std::string text;
            for (const auto& line : log->Lines()) text += line + '\n';
            ImGui::SetClipboardText(text.c_str());
        }
        ImGui::SameLine();
        ImGui::Checkbox("Auto-scroll", &mFollowLog);
        if (ImGui::BeginChild("##LuaLog", {0, ImGui::GetTextLineHeightWithSpacing() * 8}, ImGuiChildFlags_Borders))
        {
            if (log->Lines().empty()) ImGui::TextDisabled("print() の出力がここに表示されます。");
            for (const auto& line : log->Lines()) ImGui::TextWrapped("%s", line.c_str());
            if (mFollowLog && !log->Lines().empty()) ImGui::SetScrollHereY(1.f);
        }
        ImGui::EndChild();
    }
    if (!mFighter) return;
    auto& body = mFighter->GetBody();
    if (mDummy)
    {
        if (ImGui::Button("Place enemy in front")) PlaceEnemy();
        ImGui::SameLine();
        if (ImGui::Button("Remove enemy")) RemoveEnemy();
    }
    const auto& opponent = mDummy ? *mDummy : *mTarget;
    ImGui::Text("%s HP   %d / %d", mDummy ? "Companion" : "Enemy", body.GetHp(), body.GetMaxHp());
    ImGui::Text("Target HP   %d / %d    Hits   %d", opponent.GetHp(), opponent.GetMaxHp(), mHits);
    ImGui::Text("Attack collider   %s", AttackActive() ? "Active" : "Off");
    ImGui::BeginDisabled(body.IsDefeated());
    ImGui::SliderInt("Damage", &mDamage, 1, body.GetMaxHp(), "%d", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::Button(mDummy ? "Damage companion" : "Damage enemy")) body.TakeDamage(mDamage);
    ImGui::EndDisabled();
    if (body.IsDefeated() || opponent.IsDefeated())
        ImGui::TextWrapped("Restart で両方のキャラクターを初期状態に戻せます。");
}

} // namespace character_designer
