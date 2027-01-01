#pragma once

#include "KitScene/SceneLayoutDesc.h"
#include "KitScene/EnvironmentDesc.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitCharacter/Definition/CharacterCatalog.h"
#include <functional>
#include <map>
#include <memory>
#include <string>

namespace toy::kit {

class IScene;
class EventBus;
struct DamageEvent;
struct ResolvedSceneCharacters;
struct SpawnDifficultyDesc;
namespace runtime { class CharacterRuntime; struct CharacterTemplate; }

// Scene と Preview で被弾通知を共有する。生成した個体ごとに一度だけ接続する。
void BindDamageEvents(Character& body, CharacterRole role, const std::shared_ptr<EventBus>& bus);

namespace detail {

// OnDamaged から一度だけ呼ぶ。個体への参照はキューに残さない。
void EmitDamageEvents(EventBus& bus, const Character& victim, const std::string& role, const DamageEvent& hit);

//=============================================================================
// SceneCharacters
//  シーンごとに生成関数と配置済みの個体を管理する。手動で登録した型は自動登録より優先する。
//  配置した個体はシーン固有の UnloadScene を呼ぶ前に破棄する。
//=============================================================================
class SceneCharacters
{
public:
    explicit SceneCharacters(IScene& scene);
    ~SceneCharacters();
    SceneCharacters(const SceneCharacters&) = delete;
    SceneCharacters& operator=(const SceneCharacters&) = delete;

    using PlacementFactory = std::function<void(const PlacementDesc&)>;
    using EnemyFactory = std::function<void(const SpawnerDesc&)>;

    void RegisterNPC(std::string type, character::NPCFactory create);
    void RegisterEnemy(std::string type, character::EnemyFactory create);
    void RegisterCompanion(std::string type, character::CompanionFactory create);
    void RegisterNPC(std::string type, PlacementFactory fn);
    void RegisterCompanion(std::string type, PlacementFactory fn);
    void RegisterEnemy(std::string type, EnemyFactory fn);

    void RegisterPlayer(CharacterDesc data);
    const runtime::CharacterTemplate* PlayerTemplate(const std::string& id) const;
    const auto& Players() const { return mPlayers; }
    // 同じ型の敵を配置するたびに、生成した本体を通知する。
    void OnEnemySpawned(std::string type, std::function<void(Character&)> callback)
    {
        mEnemySpawned.insert_or_assign(std::move(type), std::move(callback));
    }

    void OnNPCSpawned(std::string type, std::function<void(Prefab&)> callback)
    {
        mNPCSpawned.insert_or_assign(std::move(type), std::move(callback));
    }

    const auto& NPCs() const { return mNPCFactories; }
    const auto& Enemies() const { return mEnemyFactories; }
    const auto& Companions() const { return mCompanionFactories; }
    std::string CharacterDisplayName(const std::string& id) const;
    const auto& CharacterNames() const { return mCharacterNames; }

    void SetPlayer(Prefab& body, bool placed = false);
    bool OwnPlayer(std::unique_ptr<IAgent> player, bool placed = false);
    Prefab* Player() const { return mPlayer.Resolve(); }
    void ProcessPlayerInput(const InputState& input);
    void UpdatePlayer(float dt);
    void StopFootsteps();
    runtime::CharacterRuntime* PlayerRuntime();
    std::map<std::string, InteractionSpec> Interactions(const SceneLayoutDesc& layout) const;
    std::vector<TargetHandle> PartyMembers() const;
    TargetHandle PlacedNPC(const std::string& id) const;
    void SetNPCDialogue(Prefab* speaker, bool playing);
    const auto& PlayerDefinitions() const { return mPlayerDefinitions; }
    bool ManuallyRegistered(const std::string& id) const;
    void Install(ResolvedSceneCharacters definitions);

    // NPC、仲間、敵の出現地点の順に登録済みの生成関数へ渡す。プレイヤーは別途 SetPlayer で指定する。
    void ApplyPhase(const SceneLayoutDesc& layout);
    void PlaceLayout(const SceneLayoutDesc& layout, const SpawnDifficultyDesc& difficulty);
    void SyncPhase();
    void Update(float dt);
    const CharacterRenderStyle& DefaultRendering() const { return mRendering.defaults; }
    void SetRendering(const CharacterRendering& rendering);
    void Clear();

private:
    void AttachEvents(IAgent& agent, CharacterRole role, const std::string& placementId = {});
    void RemoveAutomatic(const std::string& id);
    void PlaceNPC(const SceneLayoutDesc& layout, const PlacementDesc& item);
    void SpawnNPC(const std::string& id, const PlacementDesc& item);
    void AddNPC(const PlacementDesc& item, std::unique_ptr<IAgent> npc);
    void PlaceCharacter(Prefab& body, const PlacementDesc& item);
    void SpawnEnemies(const SpawnerDesc& desc, character::EnemyFactory create);

    IScene& mScene;
    CharacterRendering mRendering;
    std::map<std::string, runtime::CharacterTemplate> mTemplates;
    std::map<std::string, character::EnemyFactory> mEnemyCreators;
    character::CharacterCatalog mCatalog; // 演出には Player なども参加できる。
    character::CharacterCatalog mPlayers;
    std::map<std::string, CharacterDesc> mPlayerDefinitions;
    std::map<std::string, std::function<void(Character&)>> mEnemySpawned;
    std::map<std::string, std::function<void(Prefab&)>> mNPCSpawned;
    std::map<std::string, PlacementFactory> mNPCFactories, mCompanionFactories;
    std::map<std::string, EnemyFactory> mEnemyFactories;
    std::map<std::string, std::string> mCharacterNames; // 自動登録した ID のみ

    struct Active;
    std::unique_ptr<IAgent> mOwnedPlayer; // NPC と敵を先に破棄する
    std::unique_ptr<Active> mActive;
    TargetHandle mPlayer;
    uint64_t mPlayerBoard{};
};

} // namespace detail
} // namespace toy::kit
