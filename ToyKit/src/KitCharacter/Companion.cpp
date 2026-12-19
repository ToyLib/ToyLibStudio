#include "KitCharacter/CharacterRuntime.h"
#include "KitStudio/StudioPaths.h"
#include "FighterStates.h"
#include "KitCharacter/Companion.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/Behavior/CombatBehavior.h"

namespace toy::kit::character {
namespace {

class FollowLeaderAction final : public IAction
{
public:
    FollowLeaderAction(TargetHandle leader, const CombatBehaviorDesc& desc, CompanionDesc distances)
        : mLeader(leader), mDistances(distances), mIdle(desc.motions.idle),
          mRun(desc.motions.chase), mSpeed(desc.personality.moveSpeed) {}

    void OnEnter(const ActionContext&) override { mClip = -1; mFollowing = false; }
    void OnResume(const ActionContext& ctx) override { OnEnter(ctx); }

    void OnUpdate(const ActionContext& ctx, float dt) override
    {
        const auto* leader = mLeader.Resolve();
        // 境界付近で走行と待機を繰り返さないよう、追従の開始距離と停止距離を分ける。
        mFollowing = leader && leader->IsActive() && !leader->IsDefeated() &&
            GetDistanceXZ(ctx.body, leader->GetPosition()) > (mFollowing ? mDistances.stopDistance : mDistances.followDistance);
        if (mFollowing)
        {
            FaceTowardPointXZ(ctx.body, leader->GetPosition());
            MoveTowardPointXZ(ctx.body, leader->GetPosition(), mSpeed, dt, mDistances.stopDistance);
        }
        const int clip = mFollowing ? mRun : mIdle;
        if (clip != mClip)
        {
            ctx.body.CrossFadeAnimation(clip, 0.2f);
        }
        mClip = clip;
    }

private:
    TargetHandle mLeader;
    CompanionDesc mDistances;
    int mIdle, mRun;
    float mSpeed;
    bool mFollowing { false };
    int mClip       { -1 };
};

class FollowLeaderBehavior final : public CompositeBehavior<CombatState>
{
public:
    explicit FollowLeaderBehavior(const CharacterData& c)
        : CompositeBehavior(CombatState::Idle),
          desc(MakeCombatBehaviorDesc(c, {Routine::Idle, CombatTrigger::None})), distances(c.companion) {}
    void OnStart(Prefab& body) override
    {
        AddAction(CombatState::Idle, std::make_unique<FollowLeaderAction>(StateContext()->LeaderRef(), desc, distances));
        CompositeBehavior::OnStart(body);
    }
private:
    CombatBehaviorDesc desc;
    CompanionDesc distances;
};

class CompanionBehavior final : public CombatBehavior
{
public:
    CompanionBehavior(Prefab& leader, const CombatBehaviorDesc& desc, CompanionDesc distances)
        : CombatBehavior(desc, CombatState::Idle), mLeader(leader.GetTargetHandle()), mDistances(distances)
    {
        EnableEnemyTeamTargeting();
        AddAction(CombatState::Idle, std::make_unique<FollowLeaderAction>(mLeader, desc, distances));
        AddSightTrigger(*this, {CombatState::Idle}, desc.disengageDistance);
    }

    void OnUpdate(Prefab& body, float dt) override
    {
        const auto* leader = mLeader.Resolve();
        // 離れすぎたら合流するまで索敵を止める。
        mReturning = !leader || !leader->IsActive() || leader->IsDefeated() ||
            GetDistanceXZ(body, leader->GetPosition()) > (mReturning ? mDistances.returnDistance : mDistances.maxLeaderDistance);
        UpdateCombat(body, dt, !mReturning);
    }

private:
    TargetHandle mLeader;
    CompanionDesc mDistances;
    bool mReturning { false };
};
} // namespace

std::unique_ptr<IBehavior> MakeFollowLeaderBehavior(const CharacterData& c)
{
    return std::make_unique<FollowLeaderBehavior>(c);
}

CharacterDesc MakeCompanionDesc(const CharacterData& c)
{
    auto body = MakeCharacterDesc(c);
    body.colliderFlags = toy::C_PLAYER_TEAM | toy::C_BODY | toy::C_FOOT | toy::C_GROUND | toy::C_WALL;
    body.enableVision = true;
    body.visionFilter = EnemyBodyFilter();

    return body;
}

std::unique_ptr<TypedAgent<Character>> CreateCompanion(const CharacterData& c, toy::Application* app,
                                           const Vector3& pos, Prefab& leader)
{
    if (!c.hasCombat || !(c.stateGraph.empty() ? c.companion.IsValid() : c.companion.ValidRegroup()))
    {
        return nullptr;
    }
    if (!c.stateGraph.empty())
    {
        auto registry = runtime::CharacterRegistry::ForProject(StudioPaths::Base(*app->GetAssetManager()), c);
        return std::make_unique<runtime::CharacterRuntime>(app, c, AgentPlacement{pos}, &leader, std::move(registry));
    }
    auto body = MakeCompanionDesc(c);
    if (c.behavior.machine) return MakeFighterAgent(c, app, pos, body, &leader, EnemyTargeting::Fixed);
    const auto ai = MakeCombatBehaviorDesc(c, {Routine::Idle, CombatTrigger::OnSight});
    return MakeCombatAgent(app, pos, body, c.motions, std::make_unique<CompanionBehavior>(leader, ai, c.companion));
}

} // namespace toy::kit::character
