#include "KitCharacter/NPCRegistry.h"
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
        if (c.behavior.machine) BindStates(*mNPC->States(), c);
        else if (auto* lua = Script()) mStates.push_back({"NPC", "ToyKit.Lua", c.behavior.script, lua});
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
        if (!mFighter) throw std::runtime_error("Cannot create fighter");
        if (c.behavior.machine) BindStates(*mFighter->States(), c);
        mFighter->GetBody().OnAttackHit().Connect([this](const toy::kit::AttackHitEvent& e) {
            if (e.damage > 0) ++mHits;
        });
    }
    Body().SetPositionBoundsXZ(Vector3(-48, 0, -48), Vector3(48, 0, 48));
}

BehaviorTest::~BehaviorTest()
{
    if (mNPC) mNPC->Stop();
    if (mFighter) mFighter->Stop();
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

void BehaviorTest::Update(float dt)
{
    toy::kit::FaceTowardPointXZ(*mTarget, Body().GetPosition());
    if (mNPC)
    {
        if (Advance(dt)) mNPC->Update(dt);
    }
    else
    {
        if (mMachine && !Advance(dt)) return;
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
    const auto* ai = toy::kit::character::ActiveCombat(mFighter->GetBehavior());
    if (!ai) return mMachine ? std::string_view(mMachine->Current()).data() : "Idle";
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
    if (mMachine) mMachine->Context().SetTarget({});
    else if (auto* ai = dynamic_cast<toy::kit::character::CombatBehavior*>(mFighter->GetBehavior()))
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
    if (!Script() && !mMachine) return;
    DrawPlayback(Script());
    if (!mMachine || mFighter) return;
    bool present = HasTarget();
    if (ImGui::Checkbox("Target present", &present)) SetTargetPresent(present);
}

void BehaviorTest::DrawStatus()
{
    ImGui::SeparatorText("Live behavior");
    DrawState();
    ImGui::Text("%s   %s", mMachine ? "Activity" : "State", StateName());
    if (!HasTarget()) ImGui::TextDisabled("No target");
    else ImGui::Text("Sensor   %s    %s distance   %.2f", Body().HasSensorHit() ? "Detected" : "Clear",
                mDummy ? "Leader" : "Target", toy::kit::GetDistanceXZ(Body(), TargetPosition()));
    if (auto* script = Script())
    {
        const auto& pos = Body().GetPosition();
        ImGui::Text("X %.2f   Z %.2f   Speed %.2f", pos.x, pos.z, script->MoveSpeed());
        DrawLua(script);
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
