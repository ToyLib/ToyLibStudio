#include "PlayerTest.h"
#include "KitScript/LuaBehavior.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/ColliderFlags.h"
#include <imgui.h>

namespace character_designer {

PlayerTest::PlayerTest(toy::Application& app, const toy::kit::character::CharacterData& player,
                       PlayerTestMode mode, const toy::kit::character::CharacterData& target)
    : mCameras(*app.GetCameraManager()), mPrevious(mCameras.ActiveHandle()),
      mPlayer(toy::kit::character::CreatePlayer(player, &app, {}, {}, true))
{
    using namespace toy::kit::character;
    if (player.behavior.machine) mStates = player.behavior.machine->states;
    const Vector3 low(-48, 0, -48), high(48, 0, 48);
    Body().SetPositionBoundsXZ(low, high);
    Body().OnAttackHit().Connect([this](const toy::kit::AttackHitEvent& hit) {
        if (hit.damage > 0) ++mHits;
    });
    if (mode == PlayerTestMode::Enemy)
    {
        mEnemy = CreateEnemy(target, &app, Vector3(0, 0, 8), &Body());
        mEnemy->GetBody().SetPositionBoundsXZ(low, high);
        toy::kit::FaceTowardPointXZ(mEnemy->GetBody(), Body().GetPosition());
    }
    else if (mode == PlayerTestMode::Dummy)
    {
        auto desc = MakeCharacterDesc(target);
        desc.colliderFlags = toy::C_FOOT | toy::C_HURTBOX | toy::C_ENEMY_TEAM;
        desc.enableAttackCollider = false;
        for (auto pos : {Vector3(0, 0, 2), Vector3(3, 0, 6)})
        {
            auto dummy = std::make_unique<toy::kit::Character>(&app, desc);
            dummy->SetPosition(pos);
            dummy->PlayAnimation(target.role == CharacterRole::Player ? target.player.motions.idle : target.motions.idle);
            toy::kit::FaceTowardPointXZ(*dummy, Body().GetPosition());
            mDummies.push_back(std::move(dummy));
        }
    }
}

PlayerTest::~PlayerTest()
{
    // Actor の回収より先にカメラと判定を外す。Restart でも旧個体を残さない。
    mPlayer->Stop();
    mCameras.Activate(mPrevious);
    Body().SetAttackColliderActive(false);
    Body().SetCollisionEnabled(false);
    for (auto& dummy : mDummies) dummy->SetCollisionEnabled(false);
    if (mEnemy)
    {
        mEnemy->GetBody().SetAttackColliderActive(false);
        mEnemy->GetBody().SetCollisionEnabled(false);
    }
}

void PlayerTest::ReloadState(const toy::kit::character::BehaviorStateData& state, bool fileChanged)
{
    for (const auto& item : mStates)
    {
        auto* lua = dynamic_cast<toy::kit::LuaBehavior*>(States().FindBehavior(item.id));
        if (!lua) continue;
        if (item.id == state.id) lua->SetParameters(state.parameters);
        else if (!fileChanged || item.script != state.script) continue;
        lua->ReloadNPC();
    }
}

void PlayerTest::Update(float dt)
{
    if ((mPollTime += dt) >= .5f)
    {
        mPollTime = 0;
        for (const auto& item : mStates)
            if (auto* lua = dynamic_cast<toy::kit::LuaBehavior*>(States().FindBehavior(item.id)); lua && lua->PreviewChanged())
                lua->ReloadNPC();
    }
    mPlayer->Update(dt);
    if (!mEnemy) return;
    auto& enemy = mEnemy->GetBody();
    if (enemy.IsMovable() && !enemy.IsPlayingAnimationOnce()) mEnemy->Update(dt);
}

void PlayerTest::DrawStatus()
{
    auto& body = Body();
    const char* state = body.IsDefeated() ? "Defeated" : body.IsAttackColliderActive() ? "Attack" :
                        !body.IsGrounded() ? "Air" : body.IsMoving() ? "Moving" : "Idle";
    ImGui::SeparatorText("Player");
    if (!mStates.empty())
    {
        auto& states = States();
        ImGui::Text("State  %s   %.2f s", std::string(states.Current()).c_str(), states.Elapsed());
        if (!states.Pending().empty()) ImGui::Text("Pending  %s", std::string(states.Pending()).c_str());
        if (!states.TransitionError().empty()) ImGui::TextWrapped("%s", std::string(states.TransitionError()).c_str());
        if (ImGui::BeginCombo("Force state", std::string(states.Current()).c_str()))
        {
            for (const auto& item : mStates)
                if (ImGui::Selectable(item.id.c_str(), states.Current() == item.id)) states.ForceState(item.id);
            ImGui::EndCombo();
        }
        if (ImGui::CollapsingHeader("Transition history"))
            for (auto it = states.History().rbegin(); it != states.History().rend(); ++it)
                ImGui::TextWrapped("%s -> %s  %.2f s  %s", it->from.c_str(), it->to.c_str(), it->elapsed, it->reason.c_str());
        if (auto* lua = dynamic_cast<toy::kit::LuaBehavior*>(states.Behavior()))
        {
            if (!lua->IsReady()) ImGui::TextWrapped("%s", lua->LastError().c_str());
            if (!lua->ReloadError().empty()) ImGui::TextWrapped("%s", lua->ReloadError().c_str());
            if (ImGui::CollapsingHeader("Lua self"))
                for (const auto& [key, value] : lua->InspectSelf()) ImGui::TextWrapped("%s = %s", key.c_str(), value.c_str());
        }
    }
    ImGui::Text("%s   HP %d / %d   Hits %d", state, body.GetHp(), body.GetMaxHp(), mHits);
    ImGui::Text("Lock on: %s   Attack collider: %s", body.IsTargetLocked() ? "Locked" : "Free",
                body.IsAttackColliderActive() ? "Active" : "Off");
    const auto pos = body.GetPosition();
    ImGui::Text("XYZ   %.1f   %.1f   %.1f", pos.x, pos.y, pos.z);
    if (mEnemy) ImGui::Text("Enemy HP   %d", mEnemy->GetBody().GetHp());
    for (size_t i = 0; i < mDummies.size(); ++i)
        ImGui::Text("Dummy %d HP   %d", int(i + 1), mDummies[i]->GetHp());
    ImGui::TextWrapped("プレビュー画面で操作。左スティックで移動、右スティックでカメラ操作。");
    if (!mStates.empty()) return;
    ImGui::TextWrapped("既定キー：矢印で移動、WASD でカメラ、Z でジャンプ、C で攻撃、左 Shift でロック、X で解除、Q / E で対象切替。");
    ImGui::TextWrapped("A: ジャンプ / X: 攻撃 / L2: ロック / B: 解除 / L1・R1: 対象切替");
    if (body.IsDefeated()) ImGui::TextWrapped("Restart で再開できます。");
}

} // namespace character_designer
