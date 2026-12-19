#include "Utils/Log.h"
#include "KitStudio/StudioPaths.h"
#include "KitScript/LuaBehavior.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitCharacter/NPCRegistry.h"
#include "KitCharacter/CharacterCatalog.h"
#include "KitCharacter/Behavior/CombatBehavior.h"
#include "KitBehavior/MakeAgent.h"
#include "Asset/Animation/AnimationClip.h"
#include "Asset/AssetManager.h"

namespace toy::kit::character {
namespace {
Vector3 XYZ(const std::array<float, 3>& v)
{
    return Vector3(v[0], v[1], v[2]);
}

void ApplyBody(const CharacterData& c, CharacterDesc& body)
{
    body.model = c.model;
    body.markers = c.markers;
    body.idleClip = c.motions.idle;
    body.enableGroundPose = c.enableGroundPose;
    body.footstepSound = c.footstepSound;
    body.footstepVolume = c.footstepVolume;
    body.displayName = c.appearance.font.empty() ? "" : c.name;
    body.fontPath = c.appearance.font;
    body.fontSize = c.appearance.fontSize;
    body.nameColor = XYZ(c.appearance.nameColor);
    body.candidateTexture = c.appearance.candidateTexture;
    body.fitToGroundPlane = c.appearance.fitToGroundPlane;
    body.lockedTexture = c.appearance.lockedTexture;
    body.useSceneNameBoard = c.appearance.useSceneNameBoard;
    body.nameMaxDistance = c.appearance.nameMaxDistance;
    body.nameFadeDistance = c.appearance.nameFadeDistance;
    body.nameYOffset = c.appearance.nameHeight;
    body.cancelRootTranslationBone = c.appearance.rootBone;
    body.toonRender = c.appearance.toon;
    body.contourFactor = c.appearance.contour;
    body.scale = c.scale;
    body.yawOffsetDeg = c.yaw;
    body.colliderOffset = XYZ(c.body.offset);
    body.colliderScale = XYZ(c.body.scale);
    body.visionFovDeg = c.fov;
    body.visionMaxDist = c.sight;
    body.visionNearDist = c.nearDistance;
    body.visionRequireLOS = c.requireLOS;
}

void ConfigureAIBody(CharacterDesc& body, toy::ColliderFilter filter)
{
    body.colliderFlags = toy::C_GROUND | toy::C_WALL | toy::C_FOOT;
    body.enableVision = true;
    body.visionFilter = filter;
}
} // namespace

CharacterDesc MakeCharacterDesc(const CharacterData& c)
{
    CharacterDesc body;
    ApplyBody(c, body);
    body.maxHp = c.hp;
    body.showHpOnNameBoard = c.appearance.showHpOnNameBoard;
    if (c.hasCombat)
    {
        body.enableAttackCollider = true;
        body.attackColliderOffset = XYZ(c.attack.offset);
        body.attackColliderScale = XYZ(c.attack.scale);
        body.attackDamage = c.damage;
        body.despawnOnDeath = c.despawnOnDeath;
        body.knockback = c.knockback;
    }
    return body;
}

CharacterDesc MakeNPCDesc(const CharacterData& c)
{
    CharacterDesc body;
    ApplyBody(c, body);
    ConfigureAIBody(body, EnemyVisionFilter(EnemyTargeting::Fixed));
    return body;
}

std::optional<CharacterData> LoadCharacter(toy::Application& app, const std::filesystem::path& relativePath)
{
    namespace fs = std::filesystem;
    auto* assets = app.GetAssetManager();
    const fs::path root = StudioPaths::Base(*assets);
    try
    {
        auto c = ReadCharacterAsset(root, relativePath);
        const auto [meshMount, meshRelative] = assets->SplitPath(c.model);
        auto mesh = assets->GetMesh(meshMount, meshRelative);
        if (!mesh || !ValidMotions(c, mesh->GetAnimationClips().size()))
        {
            throw std::runtime_error("Invalid character animation");
        }
        return c;
    }
    catch (const std::exception& e)
    {
        toy::LogError("%s : %s", relativePath.string().c_str(), e.what());
        return std::nullopt;
    }
}

// 再出現までに JSON が更新される場合があるので、生成のたびに Role も確認する。
std::optional<CharacterData> LoadForRole(toy::Application& app, const std::filesystem::path& path,
                                            CharacterRole role)
{
    auto c = LoadCharacter(app, path);
    if (c && c->role != role)
    {
        toy::LogError("%s : expected role %s", path.string().c_str(), RoleNames[static_cast<int>(role)]);
        return std::nullopt;
    }
    return c;
}

CompanionFactory MakeCompanionFactory(std::filesystem::path path)
{
    return [path = std::move(path)](toy::Application* app, const Vector3& pos, Prefab& leader) {
        auto c = LoadForRole(*app, path, CharacterRole::Companion);
        return c ? CreateCompanion(*c, app, pos, leader) : nullptr;
    };
}

NPCFactory MakeNPCFactory(std::filesystem::path path)
{
    return [path = std::move(path)](toy::Application* app, const Vector3& pos, Prefab* target) {
        auto c = LoadForRole(*app, path, CharacterRole::NPC);
        return c ? CreateNPC(*c, app, pos, target) : nullptr;
    };
}

// 生成時の設定は一時オブジェクトの場合があるため、被弾通知にはクリップ番号を値で渡す。
static void ConfigureCombatAgent(Agent<Character>& agent, const CharacterDesc& bodyDesc, const CharacterMotions& motions)
{
    auto& body = agent.GetBody();
    // 初回の待機は既定のクリップ0（死亡）からブレンドせず、指定した姿勢で出現させる。
    body.PlayAnimation(motions.idle);
    body.OnDamaged().Connect([&body, states = agent.States(), deathClip = motions.death, hitReactClip = motions.hitReact,
                              despawnOnDeath = bodyDesc.despawnOnDeath]
                             (const toy::kit::DamageEvent& event)
    {
        body.SetAttackColliderActive(false);
        if (event.remainingHp == 0)
        {
            states->ApplyRequired();
            body.PlayAnimationOnce(deathClip, -1); // 遷移先なしで最後のポーズを保持する。
            body.BeginDying(despawnOnDeath);
        }
        else
        {
            body.PlayAnimationOnce(hitReactClip);
        }
        body.StartHitStop(0.08f);
    });
}

std::unique_ptr<Agent<Character>> MakeFighterAgent(const CharacterData& c, toy::Application* app,
    const Vector3& position, const CharacterDesc& body, Prefab* target, EnemyTargeting targeting)
{
    const auto assets = app->GetAssetManager()->ResolvePath(toy::Mount::Assets, {});
    const auto& registry = CharacterStateRegistry::ForAssets(assets, c.role);
    auto states = BuildCharacterStates(c, target, assets, registry, false, {}, targeting);
    auto agent = std::make_unique<Agent<Character>>(app, AgentPlacement{position}, std::move(states), body);
    ConfigureCombatAgent(*agent, body, c.motions);
    return agent;
}

std::unique_ptr<Agent<Character>> MakeCombatAgent(toy::Application* app, const Vector3& position,
                                                 const CharacterDesc& bodyDesc, const CharacterMotions& motions,
                                                 std::unique_ptr<IBehavior> behavior)
{
    auto agent = toy::kit::MakeAgent(app, bodyDesc, std::move(behavior), position);
    ConfigureCombatAgent(*agent, bodyDesc, motions);
    return agent;
}

CombatBehaviorDesc MakeCombatBehaviorDesc(const CharacterData& c, RoutineData settings)
{
    const auto& b = c.behavior;
    // 戦闘の数値がないキャラクターは、指定されても戦闘に入らない。
    const auto trigger = c.hasCombat ? settings.trigger : CombatTrigger::None;
    if (trigger != settings.trigger)
    {
        toy::LogWarn("%s : no combat values, combat is disabled", c.id.c_str());
    }

    CombatBehaviorDesc ai;
    ai.motions = c.motions;
    if (!c.hasCombat)
    {
        // 非戦闘用JSONで検証済みのクリップは idle と flee のみ。
        auto& motions = ai.motions;
        for (const auto& binding : MotionBindings)
        {
            if (!binding.AppliesTo(false))
            {
                motions.*binding.member = motions.idle;
            }
        }
        motions.wander = motions.returnHome = motions.flee;
    }
    if (settings.routine == Routine::Flee)
    {
        ai.roaming = b.flee;
    }
    if (settings.routine == Routine::Wander || settings.routine == Routine::Flee)
    {
        ai.wanderRadius = b.wanderRadius;
    }
    ai.trigger = trigger;
    ai.targeting = b.targeting;
    ai.disengageDistance = b.disengageDistance;
    ai.personality = b.personality;
    return ai;
}

//=============================================================================
// 敵の生成
//  本体の所属と視界を設定してから行動を組み合わせる。
//  独自の生成関数を使う場合は、追跡対象の設定もその関数に任せる。
//=============================================================================
CharacterDesc MakeEnemyDesc(const CharacterData& c, EnemyTargeting targeting)
{
    auto body = MakeCharacterDesc(c);
    ConfigureAIBody(body, EnemyVisionFilter(targeting));
    body.colliderFlags |= toy::C_HURTBOX | toy::C_ENEMY_TEAM;
    return body;
}

static std::unique_ptr<Agent<Character>> CreateEnemyImpl(const CharacterData& c, const RoutineData& settings,
                                              toy::Application* app, const Vector3& pos, toy::kit::Prefab* target,
                                              const EnemyBehaviorFactory& factory, EnemyTargeting targeting)
{
    auto body = MakeEnemyDesc(c, targeting);
    if (c.behavior.machine && !factory)
        return MakeFighterAgent(c, app, pos, body, target, targeting);
    const auto ai = MakeCombatBehaviorDesc(c, settings);
    body.enableAttackCollider = ai.trigger != CombatTrigger::None;

    std::unique_ptr<IBehavior> behavior;
    if (factory)
    {
        behavior = factory(ai, target);
    }
    else
    {
        auto combat = BuildCombatBehavior(ai);
        if (targeting == EnemyTargeting::PlayerTeam)
        {
            combat->EnablePlayerTeamTargeting(target);
        }
        else
        {
            combat->SetTarget(target);
        }
        behavior = std::move(combat);
    }
    return MakeCombatAgent(app, pos, body, ai.motions, std::move(behavior));
}

static std::unique_ptr<TypedAgent<Character>> MakeEnemy(const CharacterData& c, toy::Application* app,
    const Vector3& pos, Prefab* target, const EnemyBehaviorFactory& factory, EnemyTargeting targeting)
{
    if (c.stateGraph.empty() || factory)
        return CreateEnemyImpl(c, c.behavior.standard, app, pos, target, factory, targeting);
    auto registry = runtime::CharacterRegistry::ForProject(StudioPaths::Base(*app->GetAssetManager()), c);
    return std::make_unique<runtime::CharacterRuntime>(app, c, AgentPlacement{pos}, target,
                                                        std::move(registry), nullptr, targeting);
}

EnemyFactory MakeEnemyFactory(std::filesystem::path path, EnemyTargeting targeting)
{
    return [path = std::move(path), targeting](toy::Application* app, const Vector3& pos, Prefab* target) {
        auto c = LoadForRole(*app, path, CharacterRole::Enemy);
        try { return c ? MakeEnemy(*c, app, pos, target, {}, targeting) : nullptr; }
        catch (const std::exception& e)
        {
            toy::LogError("[Enemy] %s: %s", path.string().c_str(), e.what());
            return std::unique_ptr<TypedAgent<Character>>{};
        }
    };
}

std::unique_ptr<TypedAgent<Character>> CreateEnemy(const CharacterData& c, toy::Application* app,
                                   const Vector3& pos, toy::kit::Prefab* target,
                                   const EnemyBehaviorFactory& factory)
{
    return MakeEnemy(c, app, pos, target, factory, EnemyTargeting::Fixed);
}

std::unique_ptr<Agent<Character>> CreateEnemy(const CharacterData& c, const RoutineData& settings, toy::Application* app,
                                        const Vector3& pos, toy::kit::Prefab* target)
{
    return CreateEnemyImpl(c, settings, app, pos, target, {}, EnemyTargeting::Fixed);
}

std::unique_ptr<IAgent> CreateNPC(const CharacterData& c, toy::Application* app,
                               const Vector3& pos, toy::kit::Prefab* target, bool luaPreview)
{
    if (!c.stateGraph.empty())
    {
        auto registry = runtime::CharacterRegistry::ForProject(StudioPaths::Base(*app->GetAssetManager()), c);
        return std::make_unique<runtime::CharacterRuntime>(app, c, AgentPlacement{pos}, target, std::move(registry));
    }
    if (!c.behavior.machine)
        return CreateNPC(c, c.behavior.standard.routine, app, pos, target, luaPreview);
    try
    {
        const auto assets = app->GetAssetManager()->ResolvePath(toy::Mount::Assets, {});
        const auto& registry = CharacterStateRegistry::ForAssets(assets);
        auto states = BuildCharacterStates(c, target, assets, registry, luaPreview);
        return std::make_unique<Agent<Character>>(app, AgentPlacement{pos}, std::move(states), MakeNPCDesc(c));
    }
    catch (const std::exception& e)
    {
        if (luaPreview) throw;
        toy::LogError("[NPC] %s: %s", c.id.c_str(), e.what());
        return nullptr;
    }
}

std::unique_ptr<IAgent> CreateNPC(const CharacterData& c, Routine routine, toy::Application* app,
                              const Vector3& pos, toy::kit::Prefab* target, bool luaPreview)
{
    auto body = MakeNPCDesc(c);
    std::filesystem::path assets;
    if (routine == Routine::Lua && app && app->GetAssetManager())
        assets = app->GetAssetManager()->ResolvePath(toy::Mount::Assets, {});
    auto behavior = BuildNPCBehavior(c, routine, target, assets);
    const bool scripted = routine == Routine::Lua && behavior;
    if (luaPreview)
    {
        if (auto* lua = dynamic_cast<LuaBehavior*>(behavior.get())) lua->EnablePreview();
    }
    auto npc = toy::kit::MakeAgent(app, body, std::move(behavior), pos);
    if (!scripted) npc->GetBody().PlayAnimation(c.motions.idle);
    return npc;
}
} // namespace toy::kit::character
