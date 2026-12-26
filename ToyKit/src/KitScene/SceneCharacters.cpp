#include "KitSpawn/SpawnDifficulty.h"
#include <span>
#include "KitScene/CastActor.h"
#include "KitEvent/StandardEvents.h"
#include "Camera/CameraManager.h"
#include "KitCharacter/CharacterRuntime.h"
#include "Utils/Log.h"
#include "KitCore/ProjectPaths.h"
#include "KitCore/DefinitionPaths.h"
#include "KitCharacter/PatrolRoute.h"
#include "KitScene/SceneCharacters.h"
#include "KitScene/IScene.h"
#include "KitCharacter/CharacterCatalog.h"
#include "PlaceRegistered.h"
#include "Asset/AssetManager.h"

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
    std::string phase;
    std::map<std::string, TargetHandle> placedNPCs;
    SpawnGroup<TypedAgent<Character>> enemies{{
        .spawnFadeSec = 0.5f, .despawnDelaySec = 0.5f, .despawnFadeSec = 1.5f
    }};
};

SceneCharacters::SceneCharacters(IScene& scene) : mScene(scene) {}
SceneCharacters::~SceneCharacters() = default;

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
}

void SceneCharacters::SetPlayer(Prefab& body, bool placed)
{
    if (mOwnedPlayer && &mOwnedPlayer->GetBody() != &body)
    {
        return;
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

// 初回 Enter の通知もここでシーンに移す。CharacterRuntime 以外の Agent は Update で更新する。
void SceneCharacters::AttachEvents(IAgent& agent, std::string role)
{
    auto* character = dynamic_cast<Character*>(&agent.GetBody());
    if (character)
    {
        auto* runtime = dynamic_cast<runtime::CharacterRuntime*>(&agent);
        EventSource source{runtime ? runtime->DefinitionId() : "", character->GetTargetHandle().InstanceId()};
        if (const auto& area = mScene.GetPlayArea()) character->SetStageCenter((area->min + area->max) * .5f);
        character->OnDespawned().Connect([this, character, role, source](const LifecycleEvent&) {
            if (character->IsStageExit()) mScene.mEvents->EmitSignal(Events::Character::Exited, {{"role", role}}, source);
        });
        character->OnDamaged().Connect([this, character, role, source](const DamageEvent& hit) {
            auto emit = [&](const char* name, EventPayload payload) {
                mScene.mEvents->EmitSignal(name, std::move(payload), source);
            };
            emit(Events::Character::Damaged, {{"role",role},{"amount",hit.amount},{"remainingHp",hit.remainingHp}});
            emit(Events::Status::HPChanged, {{"role",role},{"previousHp",hit.remainingHp+hit.amount},{"currentHp",hit.remainingHp}});
            if (character->IsDefeated()) emit(Events::Character::Died, {{"role",role}});
        });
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
    AttachEvents(*player, "Player");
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
    AttachEvents(*npc, "NPC");
    mActive->npcs.push_back(std::move(npc));
    if (!item.targetId.empty()) mActive->placedNPCs[item.targetId] = body.GetTargetHandle();
    if (mScene.mPhases.State())
    {
        mScene.RegisterPhaseTalks(item.targetId, body);
    }
    if (auto it = mNPCSpawned.find(item.type); it != mNPCSpawned.end() && it->second)
    {
        it->second(body);
    }
    if (auto it = mScene.mNPCInteractions.find(item.type); it != mScene.mNPCInteractions.end())
    {
        it->second(body);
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
        PlaceCharacter(companion->GetBody(), item);
        companion->GetBody().EnableSensorDebugLines();
        AttachEvents(*companion, "Companion");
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
void SceneCharacters::Refresh()
{
    auto* app = mScene.GetApp();
    if (!app)
    {
        return;
    }
    if (!mActive)
    {
        mActive = std::make_unique<Active>();
    }
    // 既存のスポーナーも次の生成時に ID で新しい定義を引く。
    mTemplates.clear();
    mEnemyCreators.clear();
    while (!mCharacterNames.empty())
    {
        const auto id = mCharacterNames.begin()->first;
        RemoveAutomatic(id);
    }
    mCatalog.clear();
    mPlayers.clear();
    for (const auto& [id, data] : mPlayerDefinitions)
    {
        mPlayers.emplace(id, character::CharacterEntry{data.name, data.role, {}, data.combat.has_value(), data});
    }
    const auto& assets = *app->GetAssetManager();
    const DefinitionPaths paths(assets);
    const auto definitions = std::make_shared<runtime::CharacterDefinitions>();
    auto resolve = [&](const CharacterDesc& data) {
        auto registry = runtime::CharacterRegistry::ForRuntime(assets, data, definitions);
        if (data.role == CharacterRole::NPC || data.role == CharacterRole::Player)
            mScene.ConfigureRuntime(registry);
        return runtime::ResolveCharacterTemplate(std::move(registry), data);
    };
    if (paths.Enabled()) mCatalog = character::ScanCharacters(paths);
    for (const auto& [id, entry] : mCatalog)
    {
        if (mPlayerDefinitions.contains(id))
        {
            continue;
        }
        if (entry.role == CharacterRole::Player)
        {
            mPlayers.emplace(id, entry);
            continue;
        }
        if (mNPCFactories.contains(id) || mCompanionFactories.contains(id) || mEnemyFactories.contains(id))
        {
            continue;
        }
        if (entry.role == CharacterRole::None) continue;
        try
        {
            auto resolved = resolve(entry.data);
            switch (entry.role)
            {
            case CharacterRole::NPC:
                mTemplates.emplace(id, std::move(resolved));
                break;
            case CharacterRole::Companion:
                RegisterCompanion(id, character::MakeCompanionFactory(std::move(resolved)));
                break;
            case CharacterRole::Enemy:
                mEnemyCreators.emplace(id, character::MakeEnemyFactory(std::move(resolved), character::EnemyTargeting::PlayerTeam));
                break;
            default:
                continue;
            }
        }
        catch (const std::exception& e)
        {
            toy::LogError("Character %s: %s", id.c_str(), e.what());
        }
        // 編集中の不完全な定義も一覧に残す。生成時にファイルへ戻らない。
        if (entry.role == CharacterRole::NPC)
            RegisterNPC(id, [this, id](const PlacementDesc& item) { SpawnNPC(id, item); });
        else if (entry.role == CharacterRole::Enemy)
            RegisterEnemy(id, [this, id](toy::Application* app, const Vector3& pos, Prefab* target) {
                auto it = mEnemyCreators.find(id);
                return it == mEnemyCreators.end() ? nullptr : it->second(app, pos, target);
            });
        else if (!mCompanionFactories.contains(id))
            RegisterCompanion(id, [id](const PlacementDesc&) {
                toy::LogError("Unavailable companion definition: %s", id.c_str());
            });
        mCharacterNames.emplace(id, entry.name);
    }
    for (const auto& [id, entry] : mPlayers)
    {
        try { mTemplates.emplace(id, resolve(entry.data)); }
        catch (const std::exception& e) { toy::LogError("Player %s: %s", id.c_str(), e.what()); }
    }
}

void SceneCharacters::SpawnNPC(const std::string& id, const PlacementDesc& item)
{
    auto* app = mScene.GetApp();
    const auto it = mTemplates.find(id);
    if (it == mTemplates.end()) return;
    try
    {
        const auto& data = it->second.data;
        if (!character::ValidCharacterModel(*app, data)) throw std::runtime_error("Invalid model or animation");
        auto asset = it->second.Instantiate();
        if (!item.patrolGroup.empty())
        {
            const auto* layout = mScene.GetSceneLayoutDesc();
            if (!layout) return;
            asset.registry.services["Patrol"] = MakePatrolAction(*layout, item.patrolGroup,
                item.patrolSpeed, data.motions.wander, data.motions.idle);
        }
        AddNPC(item, std::make_unique<runtime::CharacterRuntime>(app, std::move(asset),
            AgentPlacement{item.position, item.rotation, item.scale}, Player()));
    }
    catch (const std::exception& e)
    {
        toy::LogError("NPC %s: %s", id.c_str(), e.what());
    }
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
    if (!character::ValidCharacterModel(*app, data)) return;
    auto desc = character::MakeNPCCreateInfo(data);
    desc.displayName.clear();
    AddNPC(item, std::make_unique<CastActor>(app, desc, item.position));
}

void SceneCharacters::ApplyPhase(const SceneLayoutDesc& layout)
{
    const auto* phase = mScene.mPhases.State();
    if (!phase || mActive->phase == mScene.mPhases.Current()) return;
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
                    if (phase->npcs.contains(item.targetId) && phase->npcs.at(item.targetId) == NPCState::ExitStage) requestExit(*body);
                    else body->Despawn();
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

void SceneCharacters::PlaceLayout(const SceneLayoutDesc& layout)
{
    if (mScene.mPhases.State())
    {
        ApplyPhase(layout);
    }
    else
    {
        for (const auto& item : layout.npcs) PlaceNPC(layout, item);
    }
    PlaceRegistered(layout.companions, mCompanionFactories);
    if (!layout.spawners.empty())
    {
        const auto& assets = *mScene.GetApp()->GetAssetManager();
        auto difficulty = mScene.mCodeDifficulty.value_or(SpawnDifficultyDesc{});
        if (const DefinitionPaths paths(assets); !mScene.mCodeDifficulty && paths.Enabled())
        {
            const auto file = paths.Resolve(DefinitionPaths::Difficulty());
            try
            {
                const auto settings = LoadSpawnDifficulty(file);
                if (settings.source) difficulty = settings.Selected();
            }
            catch (const std::exception& e)
            {
                toy::LogWarn("[Difficulty] %s: %s", file.string().c_str(), e.what());
            }
        }
        // 標準・独自の生成関数に同じ補正済みの配置を渡す。編集用の原本は保つ。
        auto spawners = layout.spawners;
        for (auto& desc : spawners) difficulty.Apply(desc);
        PlaceRegistered(spawners, mEnemyFactories);
    }
}

void SceneCharacters::SpawnEnemies(const SpawnerDesc& desc, character::EnemyFactory create)
{
    // 再出現でも各個体の生成位置に合わせて地面の高さを取り直す。
    for (const auto& point : desc.points)
    {
        Spawner<TypedAgent<Character>> spawner(desc.respawnDelaySec, [this, create, onTop = point.onTop](Vector3 pos) mutable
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
                    create = nullptr;
                    return enemy;
                }
                AttachEvents(*enemy, "Enemy");
                enemy->GetBody().EnableSensorDebugLines();
                mScene.GetStage().ConstrainToPlayArea(enemy->GetBody());
                return enemy;
            });
        spawner.AddPoint(point);
        if (auto* phase = mScene.mPhases.State()) spawner.SetState(phase->Spawner(desc.id));
        spawner.Update(0.0f, mActive->enemies);
        mActive->spawners.push_back({desc.id, std::move(spawner)});
    }
}

void SceneCharacters::SyncPhase()
{
    if (!mActive || mActive->phase == mScene.mPhases.Current()) return;
    if (const auto* layout = mScene.GetSceneLayoutDesc())
    {
        ApplyPhase(*layout);
        mScene.BindTalks();
    }
}

void SceneCharacters::Update(float dt)
{
    if (!mActive) return;
    std::erase_if(mActive->npcs, [](auto& npc) {
        if (!npc->GetBody().CanCollect()) return false;
        npc->Stop();
        return true;
    });
    for (auto& npc : mActive->npcs)
    {
        if (!npc->GetBody().IsDespawned()) npc->Update(dt);
    }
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
