#include "KitGameplay/Spawn/SpawnDifficultyDesc.h"
#include "Audio/SoundComponent.h"
#include "Engine/Core/ActorManager.h"
#include <span>
#include <random>
#include "KitScene/CastActor.h"
#include "KitEvent/StandardEvents.h"
#include "Camera/CameraManager.h"
#include "KitCharacter/CharacterRuntime.h"
#include "Utils/Log.h"
#include "KitScene/SceneDefinitionResolver.h"
#include "KitCharacter/Behavior/PatrolRoute.h"
#include "KitScene/SceneCharacters.h"
#include "KitScene/IScene.h"
#include "Layout/PlaceRegistered.h"
#include "Asset/AssetManager.h"

namespace toy::kit {

void BindDamageEvents(Character& body, CharacterRole role, const std::shared_ptr<EventBus>& bus)
{
    body.OnDamaged().Connect([dest = std::weak_ptr<EventBus>(bus), &body, role](const DamageEvent& hit) {
        if (auto events = dest.lock())
        {
            detail::EmitDamageEvents(*events, body, character::RoleNames[static_cast<int>(role)], hit);
        }
    });
}

} // namespace toy::kit

namespace toy::kit::detail {

struct SceneCharacters::Active
{
    std::vector<std::unique_ptr<IAgent>> npcs;
    std::vector<std::unique_ptr<TypedAgent<Character>>> companions;
    struct EnemyPoint
    {
        std::string id;
        Spawner<TypedAgent<Character>> spawner;
    };
    std::vector<EnemyPoint> spawners;
    std::map<std::string, std::vector<bool>> carriers;
    std::map<std::string, std::string> pools;
    std::string phase;
    std::map<std::string, TargetHandle> placedNPCs;
    SpawnGroup<TypedAgent<Character>> enemies{{
        .spawnFadeSec = 0.5f, .despawnDelaySec = 0.5f, .despawnFadeSec = 1.5f
    }};
};

SceneCharacters::SceneCharacters(IScene& scene) : mScene(scene) {}
SceneCharacters::~SceneCharacters() = default;

void SceneCharacters::SetRendering(const MeshRendering& rendering)
{
    if (mScene.mMeshRendering == rendering)
    {
        return;
    }
    auto apply = [&](Prefab& body)
    {
        if (auto* character = dynamic_cast<Character*>(&body))
        {
            rendering.Apply(*character, &mScene.mMeshRendering);
        }
    };
    if (auto* player = Player())
    {
        apply(*player);
    }
    if (mActive)
    {
        for (auto& npc : mActive->npcs)
        {
            apply(npc->GetBody());
        }
        for (auto& companion : mActive->companions)
        {
            apply(companion->GetBody());
        }
        mActive->enemies.VisitBodies(apply);
    }
}

void SceneCharacters::Clear()
{
    if (mActive)
    {
        for (auto& npc : mActive->npcs)
        {
            npc->Stop();
        }
        for (auto& companion : mActive->companions)
        {
            companion->Stop();
        }
        mActive->enemies.StopAll();
    }
    if (mOwnedPlayer)
    {
        mOwnedPlayer->Stop();
    }
    mEnemySpawned.clear();
    mNPCSpawned.clear();
    while (!mCharacterNames.empty())
    {
        const auto id = mCharacterNames.begin()->first;
        RemoveAutomatic(id);
    }
    mCatalog.clear();
    mPlayers.clear();
    mPlayerDefinitions.clear();
    mActive.reset();
    mTemplates.clear();
    mEnemyCreators.clear();
    mScene.GetActorHud().SetLockOnObserver(nullptr);
    mPlayerBoard = {};
    mPlayer = {};
    mOwnedPlayer.reset();
}

void SceneCharacters::RegisterPlayer(CharacterDesc data)
{
    if (!character::ValidId(data.id) || data.role != CharacterRole::Player)
    {
        throw std::invalid_argument("Invalid Player definition: " + data.id);
    }
    const auto id = data.id;
    mPlayerDefinitions.insert_or_assign(id, std::move(data));
}

const runtime::CharacterTemplate* SceneCharacters::PlayerTemplate(const std::string& id) const
{
    const auto it = mTemplates.find(id);
    return it == mTemplates.end() ? nullptr : &it->second;
}

void SceneCharacters::PlaceCharacter(Prefab& body, const PlacementDesc& item)
{
    body.SetPosition(item.position);
    body.SetRotation(item.rotation);
    if (item.scale)
    {
        body.SetScale(*item.scale);
    }
    mScene.GetStage().ConstrainToPlayArea(body);
    mScene.BindPreview(item.position, &body);
    if (!item.targetId.empty())
    {
        mScene.mPlaced[item.targetId] = {body.GetActorHandle(), body.GetTargetHandle()};
    }
}

void SceneCharacters::SetPlayer(Prefab& body, bool placed)
{
    if (mOwnedPlayer && &mOwnedPlayer->GetBody() != &body)
    {
        return;
    }
    if (mPlayer.Resolve() != &body)
    {
        mScene.GetActorHud().Remove(mPlayerBoard);
        mPlayerBoard = {};
        auto* character = dynamic_cast<Character*>(&body);
        mScene.GetActorHud().SetLockOnObserver(character);
        if (character)
        {
            mScene.mMeshRendering.Apply(*character);
            mPlayerBoard = mScene.ConfigureActorHud(*character, character->mDesc.nameBoard);
        }
    }
    mPlayer = body.GetTargetHandle();
    if (mScene.mApp->GetCameraManager()->Resolve(mScene.mFixedCamera))
    {
        if (auto* player = dynamic_cast<Character*>(&body))
        {
            player->SetAutoCamera(false);
        }
    }
    if (const auto* layout = mScene.GetSceneLayoutDesc(); layout && layout->player)
    {
        if (!placed)
        {
            return PlaceCharacter(body, *layout->player);
        }
        // OnStart の後に配置を上書きしない。
        mScene.BindPreview(layout->player->position, &body);
    }
    mScene.GetStage().ConstrainToPlayArea(body);
}

void EmitDamageEvents(EventBus& bus, const Character& victim, const std::string& role, const DamageEvent& hit)
{
    const EventSource source{victim.DefinitionId(), victim.GetTargetHandle().InstanceId(), {}, victim.PlacementId()};
    bus.EmitSignal(Events::Character::Damaged, {{"role", role}, {"amount", hit.amount},
                                               {"remainingHp", hit.remainingHp}}, source);
    bus.EmitSignal(Events::Status::HPChanged, {{"role", role}, {"previousHp", hit.remainingHp + hit.amount},
                                              {"currentHp", hit.remainingHp}}, source);
    if (victim.IsDefeated())
    {
        bus.EmitSignal(Events::Character::Died, {{"role", role}}, source);
    }

    // 近接と弾の双方が DamageEvent に攻撃者を載せる。OnAttackHit は近接の即時反応専用。
    if (const auto* attacker = dynamic_cast<const Character*>(hit.attacker.Resolve()))
    {
        bus.EmitSignal(Events::Attack::Hit, {{"victimId", source.definitionId},
            {"victimInstanceId", std::to_string(source.instanceId)}, {"amount", hit.amount},
            {"remainingHp", hit.remainingHp}}, {attacker->DefinitionId(), hit.attacker.InstanceId(), {}, attacker->PlacementId()});
    }
}

// 初回 Enter の通知もここでシーンに移す。CharacterRuntime 以外の Agent は Update で更新する。
void SceneCharacters::AttachEvents(IAgent& agent, CharacterRole type, const std::string& placementId)
{
    const std::string role = character::RoleNames[static_cast<int>(type)];
    auto* character = dynamic_cast<Character*>(&agent.GetBody());
    if (character)
    {
        character->mPlacementId = placementId;
        if (type != CharacterRole::Player)
        {
            mScene.mMeshRendering.Apply(*character);
            if (!dynamic_cast<CastActor*>(&agent))
            {
                mScene.ConfigureActorHud(*character, character->mDesc.nameBoard);
            }
        }
        EventSource source{character->DefinitionId(), character->GetTargetHandle().InstanceId(), {}, placementId};
        if (const auto& area = mScene.GetPlayArea())
        {
            character->SetStageCenter((area->min + area->max) * .5f);
        }
        character->OnDespawned().Connect([this, character, role, source](const LifecycleEvent&) {
            if (!character->IsDefeated())
            {
                mScene.mPhases.ReportDespawn(source.instanceId);
            }
            if (character->IsStageExit())
            {
                mScene.mEvents->EmitSignal(Events::Character::Exited, {{"role", role}}, source);
            }
        });
        BindDamageEvents(*character, type, mScene.mEvents);
    }
    if (auto* actor = dynamic_cast<runtime::CharacterRuntime*>(&agent))
    {
        actor->AttachEventBus(mScene.mEvents);
    }
}

bool SceneCharacters::OwnPlayer(std::unique_ptr<IAgent> player, bool placed)
{
    if (!player || mOwnedPlayer || Player())
    {
        return false;
    }
    SetPlayer(player->GetBody(), placed);
    AttachEvents(*player, CharacterRole::Player);
    mOwnedPlayer = std::move(player);
    return true;
}

void SceneCharacters::ProcessPlayerInput(const InputState& input)
{
    if (mOwnedPlayer)
    {
        mOwnedPlayer->ProcessInput(input);
    }
}

runtime::CharacterRuntime* SceneCharacters::PlayerRuntime()
{
    return dynamic_cast<runtime::CharacterRuntime*>(mOwnedPlayer.get());
}

void SceneCharacters::UpdatePlayer(float dt)
{
    if (mOwnedPlayer)
    {
        mOwnedPlayer->Update(dt);
    }
}

void SceneCharacters::RemoveAutomatic(const std::string& id)
{
    if (!mCharacterNames.erase(id))
    {
        return;
    }
    mNPCFactories.erase(id);
    mCompanionFactories.erase(id);
    mEnemyFactories.erase(id);
}

void SceneCharacters::SetNPCDialogue(Prefab* speaker, bool playing)
{
    if (!mActive || !speaker)
    {
        return;
    }
    for (auto& npc : mActive->npcs)
    {
        if (&npc->GetBody() == speaker)
        {
            if (auto* actor = dynamic_cast<runtime::CharacterRuntime*>(npc.get()))
            {
                actor->SetDialogue(playing);
            }
        }
    }
}

void SceneCharacters::RegisterNPC(std::string type, PlacementFactory fn)
{
    RemoveAutomatic(type);
    mNPCFactories.emplace(std::move(type), std::move(fn));
}

std::string SceneCharacters::CharacterDisplayName(const std::string& id) const
{
    if (const auto player = mPlayers.find(id); player != mPlayers.end() && !player->second.name.empty())
    {
        return player->second.name;
    }
    const auto entry = mCatalog.find(id);
    return entry != mCatalog.end() && !entry->second.name.empty() ? entry->second.name : id;
}

void SceneCharacters::RegisterCompanion(std::string type, PlacementFactory fn)
{
    RemoveAutomatic(type);
    mCompanionFactories.emplace(std::move(type), std::move(fn));
}

void SceneCharacters::RegisterEnemy(std::string type, EnemyFactory fn)
{
    RemoveAutomatic(type);
    mEnemyFactories.emplace(std::move(type), std::move(fn));
}

void SceneCharacters::RegisterNPC(std::string type, character::NPCFactory create)
{
    RegisterNPC(std::move(type), [this, create = std::move(create)](const PlacementDesc& item) {
        AddNPC(item, create(mScene.GetApp(), item.position, Player()));
    });
}

void SceneCharacters::AddNPC(const PlacementDesc& item, std::unique_ptr<IAgent> npc)
{
    if (!npc)
    {
        return;
    }
    auto& body = npc->GetBody();
    PlaceCharacter(body, item);
    body.EnableSensorDebugLines();
    AttachEvents(*npc, CharacterRole::NPC, item.targetId);
    mActive->npcs.push_back(std::move(npc));
    if (!item.targetId.empty())
    {
        mActive->placedNPCs[item.targetId] = body.GetTargetHandle();
    }
    if (auto it = mNPCSpawned.find(item.type); it != mNPCSpawned.end() && it->second)
    {
        it->second(body);
    }
    if (auto it = mScene.mNPCInteractions.find(item.type); it != mScene.mNPCInteractions.end())
    {
        it->second(body);
    }
    else if (const auto entry = mCatalog.find(item.type); entry != mCatalog.end() && entry->second.data.interaction)
    {
        mScene.BindInteraction(body, item.targetId, *entry->second.data.interaction);
    }
}

void SceneCharacters::RegisterCompanion(std::string type, character::CompanionFactory create)
{
    RegisterCompanion(std::move(type), [this, create = std::move(create)](const PlacementDesc& item) {
        auto* player = Player();
        if (!player)
        {
            toy::LogWarn("Companion %s requires a player in SpawnCharacters", item.type.c_str());
            return;
        }
        auto companion = create(mScene.GetApp(), item.position, *player);
        if (!companion)
        {
            return;
        }
        // 同じ配置の仲間を再生成するときも、パーティーの並びを維持する。
        const auto previous = mScene.PlacedPrefab(item.targetId);
        PlaceCharacter(companion->GetBody(), item);
        companion->GetBody().EnableSensorDebugLines();
        AttachEvents(*companion, CharacterRole::Companion, item.targetId);
        for (auto& current : mActive->companions)
        {
            if (previous.Resolve() == &current->GetBody() && current->GetBody().IsDefeated())
            {
                current->GetBody().Despawn();
                current.swap(companion);
                break;
            }
        }
        mActive->companions.push_back(std::move(companion));
    });
}

void SceneCharacters::RegisterEnemy(std::string type, character::EnemyFactory create)
{
    RegisterEnemy(std::move(type), [this, create = std::move(create)](const SpawnerDesc& desc) {
        SpawnEnemies(desc, create);
    });
}

//=============================================================================
// キャラクターの自動登録
//  前回の自動登録分だけを入れ替える。同じ ID をゲーム側が登録済みなら、そちらを優先する。
//=============================================================================
bool SceneCharacters::ManuallyRegistered(const std::string& id) const
{
    return !mCharacterNames.contains(id) &&
        (mNPCFactories.contains(id) || mCompanionFactories.contains(id) || mEnemyFactories.contains(id));
}

void SceneCharacters::Install(ResolvedSceneCharacters definitions)
{
    if (!mActive)
    {
        mActive = std::make_unique<Active>();
    }
    // 既存のスポーナーも次の生成時に ID で新しい定義を引く。
    mEnemyCreators.clear();
    while (!mCharacterNames.empty())
    {
        const auto id = mCharacterNames.begin()->first;
        RemoveAutomatic(id);
    }
    mCatalog = std::move(definitions.catalog);
    mPlayers = std::move(definitions.players);
    mTemplates = std::move(definitions.templates);
    for (const auto& [id, name] : definitions.automaticNames)
    {
        const auto role = mCatalog.at(id).role;
        if (role == CharacterRole::NPC)
        {
            RegisterNPC(id, [this, id](const PlacementDesc& item) { SpawnNPC(id, item); });
        }
        else if (role == CharacterRole::Enemy)
        {
            if (auto resolved = mTemplates.extract(id))
            {
                mEnemyCreators.emplace(id, character::MakeEnemyFactory(std::move(resolved.mapped()), character::EnemyTargeting::PlayerTeam));
            }
            RegisterEnemy(id, [this, id](toy::Application* app, const Vector3& pos, Prefab* target) {
                auto it = mEnemyCreators.find(id);
                return it == mEnemyCreators.end() ? nullptr : it->second(app, pos, target);
            });
        }
        else if (auto resolved = mTemplates.extract(id))
        {
            RegisterCompanion(id, character::MakeCompanionFactory(std::move(resolved.mapped())));
        }
        else
        {
            RegisterCompanion(id, [id](const PlacementDesc&) {
                toy::LogError("Unavailable companion definition: %s", id.c_str());
            });
        }
    }
    mCharacterNames = std::move(definitions.automaticNames);
}

void SceneCharacters::SpawnNPC(const std::string& id, const PlacementDesc& item)
{
    auto* app = mScene.GetApp();
    const auto it = mTemplates.find(id);
    if (it == mTemplates.end())
    {
        return;
    }
    try
    {
        const auto& data = it->second.data;
        if (!character::ValidCharacterModel(*app, data))
        {
            throw std::runtime_error("Invalid model or animation");
        }
        auto asset = it->second.Instantiate();
        if (!item.patrolGroup.empty())
        {
            const auto* layout = mScene.GetSceneLayoutDesc();
            if (!layout)
            {
                return;
            }
            asset.registry.services["Patrol"] = MakePatrolAction(*layout, item.patrolGroup,
                item.patrolSpeed, data.ResolveMotions().wander, data.ResolveMotions().idle);
        }
        AddNPC(item, std::make_unique<runtime::CharacterRuntime>(app, std::move(asset),
            AgentPlacement{item.position, item.rotation, item.scale}, Player()));
    }
    catch (const std::exception& e)
    {
        toy::LogError("NPC %s: %s", id.c_str(), e.what());
    }
}

std::map<std::string, InteractionSpec> SceneCharacters::Interactions(const SceneLayoutDesc& layout) const
{
    std::map<std::string, InteractionSpec> result;
    for (const auto& item : layout.npcs)
    {
        auto entry = mCatalog.find(item.type);
        if (entry != mCatalog.end() && entry->second.data.interaction)
        {
            result.emplace(item.targetId, *entry->second.data.interaction);
        }
    }
    return result;
}

std::vector<TargetHandle> SceneCharacters::PartyMembers() const
{
    std::vector<TargetHandle> members;
    auto add = [&](Character* body) {
        if (body && body->IsActive())
        {
            members.push_back(body->GetTargetHandle());
        }
    };
    add(dynamic_cast<Character*>(Player()));
    if (mActive)
    {
        for (const auto& companion : mActive->companions)
        {
            add(&companion->GetBody());
        }
    }
    return members;
}

TargetHandle SceneCharacters::PlacedNPC(const std::string& id) const
{
    const auto it = mActive->placedNPCs.find(id);
    return it == mActive->placedNPCs.end() ? TargetHandle{} : it->second;
}

void SceneCharacters::PlaceNPC(const SceneLayoutDesc& layout, const PlacementDesc& item)
{
    if (!layout.staging || !layout.staging->Contains(item.targetId))
    {
        PlaceRegistered(std::span(&item, 1), mNPCFactories);
        return;
    }
    // 同じ型でも演者に指定した配置だけは、入力や AI を持たない。
    auto* app = mScene.GetApp();
    const auto entry = mCatalog.find(item.type);
    if (entry == mCatalog.end())
    {
        toy::LogError("Missing staged character: %s", item.type.c_str());
        return;
    }
    const auto& data = entry->second.data;
    if (!character::ValidCharacterModel(*app, data))
    {
        return;
    }
    auto desc = character::MakeNPCCreateInfo(data);
    AddNPC(item, std::make_unique<CastActor>(app, desc, item.position));
}

void SceneCharacters::ApplyPhase(const SceneLayoutDesc& layout)
{
    const auto* phase = mScene.mPhases.State();
    if (!phase || mActive->phase == mScene.mPhases.Current())
    {
        return;
    }
    mActive->phase = mScene.mPhases.Current();
    auto requestExit = [this](Prefab& body) {
        if ((body.IsActive() || body.GetLifecycleState() == LifecycleState::Spawning) && !body.IsDefeated())
        {
            mScene.mEvents->EmitSignal(EventEmissionDesc{Events::Character::ExitRequested, {}, EventScope::Target},
                                       {}, body.GetTargetHandle().InstanceId());
        }
    };
    for (auto& point : mActive->spawners)
    {
        point.spawner.SetState(phase->Spawner(point.id), requestExit);
    }
    for (const auto& item : layout.npcs)
    {
        auto it = mActive->placedNPCs.find(item.targetId);
        if (!phase->Present(item.targetId))
        {
            if (it != mActive->placedNPCs.end())
            {
                if (auto* body = it->second.Resolve())
                {
                    if (phase->npcs.contains(item.targetId) && phase->npcs.at(item.targetId) == NPCState::ExitStage)
                    {
                        requestExit(*body);
                    }
                    else
                    {
                        body->Despawn();
                    }
                }
                mActive->placedNPCs.erase(it);
            }
        }
        else if (it == mActive->placedNPCs.end())
        {
            PlaceNPC(layout, item);
        }
    }
}

void SceneCharacters::PlaceLayout(const SceneLayoutDesc& layout, const SpawnDifficultyDesc& difficulty)
{
    if (mScene.mPhases.State())
    {
        ApplyPhase(layout);
    }
    else
    {
        for (const auto& item : layout.npcs)
        {
            PlaceNPC(layout, item);
        }
    }
    PlaceRegistered(layout.companions, mCompanionFactories);
    if (!layout.spawners.empty())
    {
        // 標準・独自の生成関数に同じ補正済みの配置を渡す。編集用の原本は保つ。
        auto spawners = layout.spawners;
        for (auto& desc : spawners)
        {
            difficulty.Apply(desc);
        }
        if (std::ranges::any_of(spawners, [](const auto& group) { return group.sampleCount.has_value(); }))
        {
            const auto plan = PlanSpawns(spawners, layout.dropPools, std::random_device{}());
            for (const auto& pool : layout.dropPools)
            {
                for (const auto& group : pool.groups)
                {
                    mActive->pools[group] = pool.id;
                }
            }
            const auto candidates = spawners;
            for (auto& group : spawners)
            {
                group.points.clear();
            }
            for (const auto& choice : plan)
            {
                auto& group = spawners[choice.group];
                group.points.push_back(candidates[choice.group].points[choice.point]);
                if (auto it = mActive->pools.find(group.id); it != mActive->pools.end())
                {
                    ++mScene.mDropProgress[it->second].remaining;
                    mActive->carriers[group.id].push_back(!choice.pool.empty());
                }
            }
        }
        PlaceRegistered(spawners, mEnemyFactories);
    }
}

void SceneCharacters::SpawnEnemies(const SpawnerDesc& desc, character::EnemyFactory create)
{
    int slots{};
    for (const auto& point : desc.points)
    {
        slots += static_cast<int>(point.maxAlive);
    }
    size_t index{};
    // 再出現でも各個体の生成位置に合わせて地面の高さを取り直す。
    for (const auto& point : desc.points)
    {
        const auto pool = mActive->pools[desc.id];
        const bool carrier = !pool.empty() && mActive->carriers.at(desc.id).at(index++);
        Spawner<TypedAgent<Character>> spawner(desc.respawnDelaySec, [this, create, slots, pool, carrier, failures = 0, group = desc.id, type = desc.type, onTop = point.onTop](Vector3 pos) mutable
        {
                if (!create)
                {
                    return std::unique_ptr<TypedAgent<Character>>{};
                }
                if (onTop)
                {
                    if (mScene.SnapToTop(pos))
                    {
                        pos.y += 0.2f;
                    }
                }
                auto enemy = create(mScene.GetApp(), pos, Player());
                // Spawner は失敗時に毎フレーム再試行する。定義の読み込み失敗時はシーン再読込まで止める。
                if (!enemy)
                {
                    if (pool.empty() || ++failures >= 3)
                    {
                        create = nullptr;
                        mScene.mDropFailed |= !pool.empty();
                    }
                    return enemy;
                }
                AttachEvents(*enemy, CharacterRole::Enemy);
                if (!pool.empty())
                {
                    auto& body = enemy->GetBody();
                    const auto id = body.GetTargetHandle().InstanceId();
                    const auto phase = mScene.mPhases.Current();
                    if (carrier)
                    {
                        mScene.mCarriers.insert(id);
                        body.OnDespawned().Connect([this, id, phase, &body](const LifecycleEvent&)
                        {
                            if (mScene.mCarriers.erase(id) && !body.IsDefeated() && phase == mScene.mPhases.Current())
                            {
                                mScene.mDropFailed = true;
                            }
                        });
                    }
                    body.OnDamaged().Connect([this, &body, id, phase, pool, pos, done = false](const DamageEvent&) mutable
                    {
                        if (done || !body.IsDefeated() || phase != mScene.mPhases.Current())
                        {
                            return;
                        }
                        done = true;
                        --mScene.mDropProgress.at(pool).remaining;
                        if (mScene.mCarriers.erase(id))
                        {
                            mScene.mPendingDrops[id] = {pool, body.GetPosition(), pos, phase};
                        }
                    });
                }
                mScene.mPhases.RegisterSpawn(group, enemy->GetBody().GetTargetHandle().InstanceId(), slots);
                enemy->GetBody().EnableSensorDebugLines();
                mScene.GetStage().ConstrainToPlayArea(enemy->GetBody());
                if (auto it = mEnemySpawned.find(type); it != mEnemySpawned.end() && it->second)
                {
                    // SpawnGroup 登録前のため、コールバック中の環境変更はこの個体にも反映する。
                    auto& body = enemy->GetBody();
                    const auto before = mScene.mMeshRendering;
                    it->second(body);
                    if (before != mScene.mMeshRendering)
                    {
                        mScene.mMeshRendering.Apply(body, &before);
                    }
                }
                return enemy;
            });
        spawner.AddPoint(point);
        if (auto* phase = mScene.mPhases.State())
        {
            spawner.SetState(phase->Spawner(desc.id));
        }
        spawner.Update(0.0f, mActive->enemies);
        mActive->spawners.push_back({desc.id, std::move(spawner)});
    }
}

void SceneCharacters::SyncPhase()
{
    if (!mActive || mActive->phase == mScene.mPhases.Current())
    {
        return;
    }
    if (const auto* layout = mScene.GetSceneLayoutDesc())
    {
        ApplyPhase(*layout);
    }
}

void SceneCharacters::StopFootsteps()
{
    // 会話に参加していない仲間や敵も含め、環境音や台詞には触れない。
    for (auto handle : mScene.GetApp()->GetActorManager()->ActorsWith<toy::SoundComponent>())
    {
        auto* body = dynamic_cast<Character*>(Character::FromActor(handle.Resolve()));
        if (body && body->mFootstepSound)
        {
            body->StopFootsteps();
            body->mFootstepPosition.reset();
        }
    }
}

void SceneCharacters::Update(float dt)
{
    if (!mActive)
    {
        return;
    }
    std::erase_if(mActive->npcs, [](auto& npc) {
        if (!npc->GetBody().CanCollect())
        {
            return false;
        }
        npc->Stop();
        return true;
    });
    for (auto& npc : mActive->npcs)
    {
        if (!npc->GetBody().IsDespawned())
        {
            npc->Update(dt);
        }
    }
    std::erase_if(mActive->companions, [](auto& companion)
    {
        if (!companion->GetBody().CanCollect())
        {
            return false;
        }
        companion->Stop();
        return true;
    });
    for (auto& companion : mActive->companions)
    {
        companion->Update(dt);
    }
    for (auto& point : mActive->spawners)
    {
        point.spawner.Update(dt, mActive->enemies);
    }
    mActive->enemies.Update(dt);
}
} // namespace toy::kit::detail
