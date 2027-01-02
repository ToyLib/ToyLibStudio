#pragma once
#include "Asset/AssetMountTable.h"

#include "KitCore/Project/ProjectDefaults.h"
#include "KitScene/SceneDefinitions.h"
#include "Camera/CameraRegistry.h"

#include "Engine/Core/Application.h"
#include "Engine/Core/Actor.h"
#include "Input/InputSystem.h"
#include "KitScene/Environment/SceneEnvironment.h"
#include "KitScene/Audio/SceneAudio.h"
#include "KitScene/SceneEditingSession.h"
#include "KitUI/Menu/Menu.h"
#include "KitUI/Menu/PauseMenu.h"

#include "KitScene/Stage/SceneStage.h"
#include "KitScene/SceneDiagnostics.h"
#include "KitUI/HUD/HudBindings.h"
#include "KitUI/HUD/ActorHud.h"
#include "UI/MessageBoxActor.h"
#include "KitScene/SceneCharacters.h"
#include "KitGameplay/Spawn/SpawnDifficultyDesc.h"
#include "KitScenario/Phase/PhaseController.h"
#include "KitScenario/ScenarioPlayer.h"
#include "KitEvent/EventBus.h"
#include "KitGameplay/Interaction/Interaction.h"
#include "KitWorld/Capture/SceneCaptureDesc.h"
#include <map>
#include <set>
#include <span>
#include <optional>
#include <unordered_map>
#include <string>
#include <vector>
#include <utility>
#include <functional>
#include <type_traits>

namespace toy { class ConfirmDialogActor; class NineSliceSpriteComponent; }

namespace toy::kit {

class Inventory;
class SceneDefinitionResolver;
struct SceneObjects;
struct ResolvedSceneCharacters;
namespace runtime { struct CharacterRegistry; }

struct StaticObjectDesc;
struct ObjectAsset;

struct PlayerSpawnDesc
{
    bool requiresCombat{};
    AgentPlacement fallbackPlacement{};
};

class Prefab;
class DialogueController;

// 指定した定義だけを検査中に差し替える。ポインタは CheckScene の呼び出し中だけ参照する。
struct SceneCheckInput
{
    const SceneLayoutDesc* layout{};
    const EnvironmentDesc* environment{};
    const SceneAudioDesc* audio{};
    const HudLayoutDesc* hud{};
};


//============================================================
// SceneContext
//  - Scene が Application にアクセスするための最低限の情報
//============================================================
struct SceneContext
{
    toy::Application* app{};
};

enum class SceneReloadScope
{
    Menus,
    SpawnAssets,        // 粒子、環境の粒子参照、配置候補、Character とその Projectile・Lua
    Hud,                // 割り当てとレイアウト。C++ 定義は再適用し、バインドは維持する
    Audio,              // ファイル由来の音声設定と編集原本
    CurrentEnvironment  // 選択中のプリセットと編集原本。未保存の変更は破棄する
};

//============================================================
// IScene
//  - ゲームの 1 状態（タイトル / ステージ / ムービー等）の基底
//  - シーン単位で Actor を登録し、終了時に破棄を要求する
//============================================================
class IScene
{
public:
    explicit IScene(std::string id = {});
    virtual ~IScene();

    // 空なら自動読込を行わず、コード設定を使う。
    const char* GetSceneID() const { return mSceneID.c_str(); }
    // Init から Unload まで共通。再マウントは次回の Init で反映する。
    const DefinitionPaths& Paths() const;
    const ProjectDefaults& Defaults() const;
    const PhaseController& Phases() const { return mPhases; }
    SceneStage& GetStage() { return mStage; }
    const SceneStage& GetStage() const { return mStage; }
    const SceneAudio& GetAudio() const { return mAudio; }
    bool HasCodeAudio() const { return mCodeAudio; }
    SceneEditingSession& Editing() { return mEditing; }
    const SceneEditingSession& Editing() const { return mEditing; }
    ScenePostEffect& GetPostEffect() { return mPostEffect; }
    SceneEnvironment* GetEnvironment() const { return mEnvironment.get(); }

    // シーン開始時に呼ばれる
    void Init(const SceneContext& ctx);

    // シーン終了時に呼ばれる
    // シーン登録済みで生存中の Actor に破棄を要求する
    void Unload();

    // 入力処理（必要な Scene のみ override）
    virtual void ProcessInput(const InputState& input)
    {
        if (!OpenHudMenu(input))
        {
            ProcessPlayerInput(input, input.Pressed(InputAction::Confirm));
        }
    }

    // 更新処理（必要な Scene のみ override）
    HudBindings& Hud() { return mHud; }
    ActorHud& GetActorHud() { return mActorHud; }
    // Layout の読込エラーや BlockLayout の報告があっても、編集・エラー表示のため初期化は続く。
    // ゲーム開始を止める場合は ProcessInput と Update でこの値を確認する。
    bool LayoutBlocked() const { return mLayoutBlocked; }
    bool HasCodeHud() const { return mCodeHud.has_value(); }
    // 下書きで新たに参照された地形だけを検査前に解決する。
    void PrepareDraftTerrains(const SceneLayoutDesc& draft);
    // 未保存の定義を検査する。プレイ中の配置や LayoutBlocked() の結果は変更しない。
    std::vector<std::string> CheckScene(SceneCheckInput input = {}) const;
    void Tick(float deltaTime);
    // Player の更新後、NPC などの更新前に呼ばれる。ここで変更したスコアは同じ Tick の HUD に反映される。
    virtual void Update(float deltaTime) {}
    // UIによる停止中に継続する演出だけを更新する。
    virtual void UpdatePaused(float) {}

    //========================================================
    // ポーズメニュー（GameFlow::EnablePauseMenu() したゲームのみ）
    //========================================================
    // この Scene でポーズメニューを開けるか（タイトル / ムービー等は false にする）
    virtual bool AllowsPause() const { return !mDefinitions.layout || mDefinitions.layout->allowPause; }

    // JSON がない場合は、最初の編集・演出時点の環境を初期値にする。
    SceneEnvironment& EnsureEnvironment();
    auto EnvironmentHandler()
    {
        return [this](const std::string& id, float duration = 0.f)
        {
            return ApplyScenarioEnvironment(id, duration);
        };
    }
    // DefineWorld の直後に C++ または標準パスの配置を適用する。
    // レイアウトの再読み込み後は ID から取得し直す。
    MarkerView Markers() const
    {
        const auto* layout = GetSceneLayoutDesc();
        return layout ? layout->Markers() : MarkerView{};
    }
    const MarkerDesc* FindMarker(std::string_view id) const { return Markers().Find(id); }
    const std::optional<PlayArea>& GetTerrainArea() const { return mStage.GetTerrainArea(); }
    const std::optional<PlayArea>& GetPlayArea() const { return mStage.GetPlayArea(); }
    const SceneLayoutDesc* GetSceneLayoutDesc() const { return mDefinitions.layout ? &*mDefinitions.layout : nullptr; }
    using PlacementFactory = detail::SceneCharacters::PlacementFactory;
    using EnemyFactory = detail::SceneCharacters::EnemyFactory;
    const auto& Particles() const { return mParticleFactories; }
    toy::Actor* PlayParticle(const std::string& type, const Vector3& position, float scale = 1);
    const auto& CapturePresets() const { return mCapturePresets; }
    bool IsMountedCapture(const std::string& type) const;
    Actor* HudCaptureActor(const std::string& preset) const;
    const auto& Captures() const { return mCaptures; }
    Actor* CaptureActor(const std::string& id) const
    {
        auto it = mCaptures.find(id);
        return it == mCaptures.end() ? nullptr : it->second.Resolve();
    }
    const auto& StaticObjects() const { return mStaticFactories; }
    // Layout からプレイヤーを読み込むシーンだけ編集候補を表示する。
    const auto& LayoutPlayerDefault() const { return mLayoutPlayerDefault; }
    const char* PlayerIssue(const std::string& id) const; // 選択可能なら nullptr
    const auto& Players() const { return mCharacters.Players(); }
    const auto& NPCs() const { return mCharacters.NPCs(); }
    const auto& Enemies() const { return mCharacters.Enemies(); }

    std::vector<TargetHandle> PartyMembers() const { return mCharacters.PartyMembers(); }
    const auto& Companions() const { return mCharacters.Companions(); }
    // 指定範囲だけを更新する。未初期化・対象外・適用失敗時は false。
    // 配置済みの個体、地形、台本、フェーズの更新には CreateSceneReload で再生成する。
    bool ReloadDefinitions(SceneReloadScope scope);
    std::string CharacterDisplayName(const std::string& id) const { return mCharacters.CharacterDisplayName(id); }
    const auto& CharacterNames() const { return mCharacters.CharacterNames(); }

    bool RegisterMenu(MenuDesc desc, MenuHandler handler = {});
    bool RegisterMenuProvider(std::string id, MenuContentProvider provider, MenuSelection select = {});
    void RequireMenu(const std::string& id);
    std::vector<std::string> MenuProviderIds() const;
    bool OpenMenu(const std::string& id);
    bool RefreshDetailMenu(const std::string& id, std::string message = {});
    bool IsMenuOpen(const std::string& id) const;
    bool CloseMenu(const std::string& id); // 最前面のみ

    // 取得物を受け取る所持品。共有する範囲は Game が選ぶ。
    void BindInventory(std::shared_ptr<Inventory> inventory) { mInventory = std::move(inventory); }

    // この Scene の間だけ出す項目（「再開」の次に並ぶ）
    virtual std::vector<MenuAction> GetPauseMenuItems();
    
    
    // 保存後は通常のシーン遷移で物理・スポーン枠も再構築する。
    using ReloadFactory = std::function<std::unique_ptr<IScene>()>;
    void SetReloadFactory(ReloadFactory factory) { mReload = std::move(factory); }
    bool CanReloadScene() const { return bool(mReload); }
    std::unique_ptr<IScene> CreateSceneReload() const
    {
        auto next = mReload ? mReload() : nullptr;
        if (next && !next->mReload)
        {
            next->mReload = mReload;
        }
        if (next)
        {
            next->mSceneID = mSceneID;
            next->mRegistered = mRegistered;
        }
        return next;
    }

    // 配置 ID で実行中の個体を取得。未配置・退場済みなら空。
    bool CarriesDrop(uint64_t id) const { return mCarriers.contains(id); }
    DropProgress Drops(const std::string& id) const
    {
        auto it = mDropProgress.find(id);
        return it == mDropProgress.end() ? DropProgress{} : it->second;
    }
    const auto& DropPlacements() const { return mDropPlacements; }
    bool DropFailed() const { return mDropFailed; }
    TargetHandle PlacedPrefab(const std::string& id) const;
    ActorHandle PlacedActor(const std::string& id) const;
    // 位置や表示状態を変えずに配置物の音声だけを切り替える。
    bool SetPlacementSoundEnabled(const std::string& id, bool enabled);
    bool SetPlacementActive(const std::string& id, bool active);

    struct PreviewTransform
    {
        Vector3 position;
        Quaternion rotation;
        float scale;
    };
    struct PreviewTarget
    {
        ActorHandle actor;
        TargetHandle prefab;
        PreviewTransform get() const;
        void set(const PreviewTransform& t) const;
    };
    // 地形ポリゴンだけを参照する。地形がなければ座標を維持する。
    bool SnapToTerrain(Vector3& position, float offset = 0.f) const
    { return mStage.SnapToTerrain(position, offset); }
    // 地形がない地点では Y = offset。
    Vector3 TerrainPoint(float x, float z, float offset = 0.f) const
    { return mStage.TerrainPoint(x, z, offset); }

    // 地形と Ground 属性の配置物のうち最上面を使う。未検出なら入力値を維持。
    bool SnapToTop(Vector3& position, const Vector3* source = nullptr) const;
    bool ApplyStageBackground(const Background2DDesc& background)
    { return mStage.ApplyBackground(background); }
    const PreviewTarget* FindPreviewTarget(const Vector3& position) const
    {
        auto it = mPreviewTargets.find(&position);
        if (it == mPreviewTargets.end())
        {
            return nullptr;
        }
        const auto& target = it->second;
        return target.actor.Resolve() || target.prefab.Resolve() ? &target : nullptr;
    }

    using RequestChangeFn = std::function<void(std::unique_ptr<IScene>)>;

    void SetRequestChange(RequestChangeFn fn) { mRequestChange = std::move(fn); }

    

protected:
    // 配置情報はシーン内で保持する。必要なら未登録のオブジェクト定義を読み込む。
    bool PlaceCollectible(PlacementDesc& item, const Vector3& fallback);
    std::shared_ptr<TextFont> StandardFont(int size = StandardUI::MenuFontSize) const;
    std::string ButtonLabel(Button button) const;
    std::string ButtonLabel(InputAction action) const { return ButtonLabel(ActionButton(action)); }
    // 表示前に HUD の値を更新してゲームを一時停止する。最終スコアは呼び出し前に確定させる。
    // 再挑戦には現在のシーンの登録 ID が必要。表示中、遷移先が未登録、項目が空の場合は false。
    bool ShowResult(const ResultDesc& desc = {});

    void BindPreview(const Vector3& position, Actor* actor);
    void BindPreview(const Vector3& position, Prefab* prefab);

    // DefineWorld で登録する。再走査時も同じ ID の JSON より優先する。
    void RegisterPlayer(CharacterDesc data) { mCharacters.RegisterPlayer(std::move(data)); }

    // SpawnCharacters で呼ぶ。player.type が空なら fallback、player 自体がなければ
    // 座標・向き・スケールにも desc.fallbackPlacement を使う。
    // 既に Player がいる場合や、指定した定義が見つからない・戦闘要件を満たさない場合は nullptr。
    // 生成した本体はシーンが所有する。再挑戦時には新しいシーンで取得し直す。
    Character* SpawnLayoutPlayer(const std::string& fallback = {}, const PlayerSpawnDesc& desc = {});

    // 同じ型の敵を配置するたびに、生成した本体を通知する。
    void OnEnemySpawned(std::string type, std::function<void(Character&)> callback)
    {
        mCharacters.OnEnemySpawned(std::move(type), std::move(callback));
    }

    // 自動登録・NPCFactory の生成後、配置済み本体に対して実行する。型ごとに最後の登録が有効。
    void OnNPCSpawned(std::string type, std::function<void(Prefab&)> callback)
    { mCharacters.OnNPCSpawned(std::move(type), std::move(callback)); }

    // SpawnCharacters で一体だけ登録。返す本体はシーン退出までの参照。生成失敗・重複時は nullptr。
    template<class T>
    T* SetPlayer(std::unique_ptr<TypedAgent<T>> player)
    {
        auto* body = player ? &player->GetBody() : nullptr;
        return mCharacters.OwnPlayer(std::move(player)) ? body : nullptr;
    }

    // unique_ptr の派生型からは TypedAgent<T> の T を直接推論できない。
    template<class TAgent>
        requires std::is_base_of_v<IAgent, TAgent>
    auto* SetPlayer(std::unique_ptr<TAgent> player)
    {
        using Body = std::remove_reference_t<decltype(player->GetBody())>;
        return SetPlayer<Body>(std::move(player));
    }

    runtime::CharacterRuntime* PlayerRuntime() { return mCharacters.PlayerRuntime(); }
    // ゲーム側が所有・更新する場合は本体だけを登録する。
    void SetCharacterPlayer(Prefab& body) { mCharacters.SetPlayer(body); }
    void RegisterInteraction(Prefab& target, InteractionDesc desc)
    {
        mInteractions.Add(target, std::move(desc));
    }
    // DefineWorld / SpawnCharacters で型ごとに登録。OnNPCSpawned と併用できる。
    void RegisterNPCInteraction(std::string type, InteractionDesc desc);
    void BindInteraction(Prefab& npc, const std::string& target, const InteractionSpec& spec);
    void RegisterScenarioSlot(const PhaseScenario& slot, std::string phase = {});
    // 次の登録やシーン退出をまたいで保持しない。
    const InteractionDesc* CurrentInteraction() const { return mInteractions.Find(mCharacters.Player()); }
    // 決定ボタンを変更する場合は ProcessInput から呼び出す。
    // 操作対象が応答したフレームは Player に入力を渡さず、会話開始とジャンプの同時発動を防ぐ。
    void ProcessPlayerInput(const InputState& input, bool interactPressed);

    // Layout が参照するファイル定義を登録前に調整する。ID は変更しない。
    virtual void ConfigureCapture(SceneCaptureDesc&) {}
    // DefineWorld で C++ 定義を登録する。実体は Layout 配置時または HUD 使用時に生成する。
    void RegisterSceneCapture(SceneCaptureDesc desc);
    void RegisterStaticObject(std::string type, StaticObjectDesc desc);
    void PlaceStaticObject(const ObjectAsset& asset, const PlacementDesc& item);
    void RegisterStaticObject(std::string type, PlacementFactory fn) { mStaticFactories.emplace(std::move(type), std::move(fn)); }
    // Agent を返す関数なら標準の配置・更新・再出現を利用できる。
    void RegisterNPC(std::string type, character::NPCFactory create)
    { mCharacters.RegisterNPC(std::move(type), std::move(create)); }
    void RegisterEnemy(std::string type, character::EnemyFactory create)
    { mCharacters.RegisterEnemy(std::move(type), std::move(create)); }
    void RegisterCompanion(std::string type, character::CompanionFactory create)
    { mCharacters.RegisterCompanion(std::move(type), std::move(create)); }
    void RegisterNPC(std::string type, PlacementFactory fn)
    { mCharacters.RegisterNPC(std::move(type), std::move(fn)); }
    void RegisterCompanion(std::string type, PlacementFactory fn)
    { mCharacters.RegisterCompanion(std::move(type), std::move(fn)); }
    void RegisterEnemy(std::string type, EnemyFactory fn)
    { mCharacters.RegisterEnemy(std::move(type), std::move(fn)); }

    //========================================================
    // Scene 管理下の Actor を生成する
    //  - ActorManager::Create() をラップ
    //  - 生成した Actor は自動的に Scene に登録される
    //========================================================
    template<class T, class... Args>
    T* CreateActor(Args&&... args)
    {
        T* actor = mApp->GetActorManager()->Create<T>(std::forward<Args>(args)...);
        mActors.push_back(actor->GetHandle());
        return actor;
    }

    // 標準の会話枠が配置されている間だけ利用可能。
    DialogueController* Dialogue() const { return mDialogueVisibleInLayout ? mDialogue.get() : nullptr; }
    MessageBoxActor* CreateHudMessageBox(std::string id, const MessageBoxActor::Desc& desc = {});

    // シーン終了時に自動で破棄する。描画できない環境や不正な寸法では nullptr。
    Actor* PlacePrimitive(const PrimitiveDesc& desc, const Vector3& position = Vector3::Zero,
                          const Quaternion& rotation = Quaternion::Identity, float scale = 1.f, bool shadow = true)
    { return mStage.PlacePrimitive(desc, position, rotation, scale, shadow); }
    Actor* AddCube(const Vector3& position, float size, const Vector3& color)
    { return PlacePrimitive({primitive::Cube(size), color}, position); }
    Actor* AddSphere(const Vector3& position, float radius, const Vector3& color)
    { return PlacePrimitive({primitive::Sphere{radius}, color}, position); }

    // スポーン時に ConstrainToPlayArea() で指定した Actor に適用する。
    void SetPlayArea(std::optional<PlayArea> area) { mStage.SetPlayArea(area); }
    void ConstrainToPlayArea(Prefab& prefab) const
    { mStage.ConstrainToPlayArea(prefab); }

    // 地形と PlayArea の設定後に点線を生成し、登録した Player に追従する。
    void CreatePlayAreaBoundary(const Vector3& color, bool followPlayer = true)
    { mStage.CreatePlayAreaBoundary(color, followPlayer); }
    void UpdatePlayAreaBoundary(const Vector3& observerPosition)
    { mStage.UpdatePlayAreaBoundary(observerPosition); }

    // 演出間の視点を維持し、演出中は通常カメラの割り込みを防ぐ。
    void HoldCutsceneView(std::uint64_t& viewID);
    void SetCutsceneActive(bool active);
    // 同一シーンではカメラを再利用。マーカー不足や視点と注視点の一致は false。
    bool UseFixedCamera(const Vector3& eye, const Vector3& target);
    bool UseFixedCamera(const std::string& eyeID, const std::string& targetID);

    template<class Scene>
    void RequestChange(std::unique_ptr<Scene> next)
    {
        RequestChange(PrepareScene(std::move(next)));
    }

    void EmitSignal(EventEmissionDesc emission, std::source_location location = std::source_location::current())
    {
        mEvents->EmitSignal(std::move(emission), {}, 0, location);
    }
    void EmitSignal(std::string_view name, EventPayload payload = {},
                    std::source_location location = std::source_location::current())
    {
        mEvents->EmitSignal(name, std::move(payload), {}, location);
    }
    // 遷移しなかったイベントの処理は配送後に行う。
    virtual void OnUnhandledEvent(const Event&) {}
    EventBus& GetEventBus() { return *mEvents; }
    void ConnectSlot(std::string_view name, Slot slot, EventScope scope = EventScope::Scene)
    {
        mConnections.push_back(mEvents->ConnectSlot(name, std::move(slot), scope));
    }
    bool RequestChange(const std::string& id);
    // 登録済みの現在のシーンを作り直す。遷移中や予約済みの場合は何もしない。
    bool RequestRestart();
    // 相打ちなど、作品の勝敗判定を優先する場合にフェーズの進行を止める。
    virtual bool AllowPhaseProgress() const { return true; }
    void RequestChange(std::nullptr_t) {}

    void RequestChange(std::unique_ptr<IScene> next)
    {
        if (mRequestChange)
        {
            mRequestChange(std::move(next));
        }
    }
    
    // 初期化フックは必要なものだけ実装する。JSON の内容を使えるタイミングに注意する。
    //   DefineEnvironment : 初期環境と音声を指定する。省略した項目だけ直後に JSON を読み込む。
    //   DefineWorld       : 配置・フェーズ・会話をコードで定義する。配置とフェーズは未指定なら JSON を使う。
    //   OnLayoutLoaded    : Layout の検査後に、マーカーを使ってシーン固有の配置を作る。
    //   SpawnCharacters   : プレイヤーを生成する。続いて Layout の NPC などが配置される。
    //   OnCharactersPlaced : 配置直後に作品側の再開位置などを反映する。
    //   DefineUI          : HUD の読み込み前に表示内容をスロット ID に結び付ける。
    virtual void DefineEnvironment() {}
    // DefineEnvironment 内で呼ぶ。コードで指定した設定はファイル編集の対象外。
    void SetEnvironment(EnvironmentDesc settings);
    // 生成時に一度呼び、Actor の主メッシュを環境の共通画風に連動させる。
    void UseSceneRendering(Actor& actor);
    void SetAudio(SceneAudioDesc settings);
    virtual bool ApplyScenarioEnvironment(const std::string& id, float duration = 0.f)
    {
        return EnsureEnvironment().SwitchPreset(id, duration);
    }
    // 開発用の直接開始時だけ、配置を決める前にゲーム固有の進行を準備する。
    virtual void PreparePhaseStart(const std::string&) {}
    virtual void DefineWorld() {}
    // DefineWorld 内で初期配置を指定する。指定した場合は Layout.json を読み書きしない。
    void SetLayout(SceneLayoutDesc layout);
    // DefineWorld で指定した場合はプロジェクトの Difficulty.json より優先する。
    void SetSpawnDifficulty(SpawnDifficultyDesc difficulty)
    {
        difficulty.Validate();
        mCodeDifficulty = difficulty;
    }
    // 進行を通知するイベントの発行前に、シーン内で共有する判定値を更新する。
    void SetPhaseProgress(const std::string& key, int value) { mPhases.SetProgressValue(key, value); }
    // DefineWorld で指定した場合は Phases.json を読まず、確定した配置に対して検証する。
    void SetPhases(PhaseDesc phases);
    // DefineWorld で開始地点だけを指定する。GameFlow の明示的な再開指定を優先する。
    void SetInitialPhase(std::string phase)
    {
        if (mEntryPhase.empty())
        {
            mEntryPhase = std::move(phase);
        }
    }
    // 固定カメラと会話枠を準備し、台本から呼び出せる再生関数を返す。
    std::function<bool(const std::string&)> PrepareStagedDialogue();
    // Layout の二人の演者とカメラを使って PhaseStart の台本を再生する。
    bool SetupStagedDialogue(std::function<void()> onFailure);
    // DefineUI で会話枠と配役を準備し、PhaseStart の再生方法を登録する。
    void SetPhaseScenarioPlayer(std::function<void(const std::string&)> play)
    { mPhaseScenarioPlayer = std::move(play); }
    // このシーン内で同じ eventID のファイルより優先する。C++ 同士の重複はエラー。
    void RegisterScenario(ScenarioDesc scenario);
    // シーン初期化時に読み込んだ台本より、コードで登録した同じ ID の台本を優先する。
    const ScenarioDesc& GetScenario(const std::string& eventID) const;
    virtual void ConfigureRuntime(runtime::CharacterRegistry&) {}
    // 地形と静的オブジェクトの構築後、キャラクター生成前に境界線などを設定する。
    // Layout.json が未作成でも新規の空 Layout があれば呼ばれる。必須マーカーの有無は個別に確認する。
    virtual void OnLayoutLoaded() {}
    // 起動時は OnLayoutLoaded の前に検査する。エディタからは未保存の下書きも渡されるので、
    // 配置の検査には GetSceneLayoutDesc() や Markers() の代わりに引数の SceneLayoutDesc を使う。
    virtual void ValidateLayout(const SceneLayoutDesc&, SceneDiagnostics&) const {}
    virtual void ValidateHud(const HudLayoutDesc&, SceneDiagnostics&) const {}
    virtual void SpawnCharacters() {}
    // 手動生成した個体にも同じ表示方針を適用できる。
    virtual ActorHud::Id ConfigureActorHud(Character& body, const NameBoardDesc& style);
    // NPC 配置後、HUD 読込前に呼ばれる。ここで会話枠を作り、HUD のスロット ID に値をバインドする。
    virtual void OnCharactersPlaced() {}
    virtual void DefineUI() {}
    // DefineUI で指定した場合、割り当てと HUD の JSON は参照しない。
    void SetHudLayout(HudLayoutDesc layout);

    // 呼び出し時点でシーン所有の Player・NPC は解放済み。本体へのポインタは参照しない。
    virtual void UnloadScene() {}

    
    // toy::Actor::GetApp() と同様に非 const で返す
    // （Prefab の生成など、非 const な Application API を呼ぶ場面があるため）
    toy::Application* GetApp() { return mApp; }

private:
    friend class GameFlow;
    friend class DialogueController;
    friend class SceneStage;
    friend class detail::SceneCharacters;
    // unique_ptr<IScene> へ変換する前に、初期シーンと遷移先の具体型を記録する。
    template<class Scene>
    static std::unique_ptr<IScene> PrepareScene(std::unique_ptr<Scene> next)
    {
        if constexpr (!std::is_same_v<Scene, IScene> && std::is_default_constructible_v<Scene>)
        {
            if (next && !next->mReload)
            {
                next->mReload = [] { return std::make_unique<Scene>(); };
            }
        }
        return next;
    }

    void ApplyLayout(const SceneTerrains& terrains);
    SceneLayoutReferences mReferences;
    std::string mHudFile;
    std::vector<std::string> mHudLoadIssues;
    bool mLayoutBlocked{};
    void InspectLayout(SceneDiagnostics& report, const SceneLayoutDesc* layoutDraft) const;
    void ReloadSpawnAssets();
    void ValidateNameBoardFonts(const HudNameBoards& boards) const;
    bool ApplyHud(const SceneDefinitionResolver& resolver);
    void InspectHud(SceneDiagnostics& report, const HudLayoutDesc& hud) const;
    SceneDefinitions mDefinitions;
    SceneStage mStage{*this};
    SceneAudio mAudio;
    friend class SceneEditingSession;
    std::shared_ptr<const toy::AssetMountTable> mActiveMounts;
    std::unique_ptr<const SceneDefinitionResolver> mResolver;
    SceneEditingSession mEditing{*this};
    bool mCodeAudio{};
    ScenePostEffect mPostEffect;
    std::optional<std::string> mLayoutPlayerDefault;
    bool mPlayerRequiresCombat{};
    std::map<std::string, PlacementFactory> mStaticFactories, mParticleFactories;
    std::map<std::string, ActorHandle> mCaptures;
    std::set<std::string> mAutomaticObjects;
    std::map<std::string, SceneCaptureDesc> mCapturePresets;
    std::map<std::string, ActorHandle> mHudCaptures;
    Actor* EnsureHudCapture(const std::string& preset);
    std::vector<Connection> mConnections;
    std::shared_ptr<EventBus> mEvents{std::make_shared<EventBus>()};
    void StartPhases(const SceneDefinitionResolver& resolver);
    std::uint64_t mPendingInteraction{};
    std::optional<SpawnDifficultyDesc> mCodeDifficulty;
    std::optional<PhaseDesc> mCodePhases;
    ScenarioCatalog mCodeScenarios;
    bool mDirectPhaseStart{};
    std::string mEntryPhase;
    PhaseController mPhases;
    std::function<void(const std::string&)> mPhaseScenarioPlayer;
    void UpdatePhaseScreen(float deltaTime);
    float mScreenTime{};
    bool mScreenFinished{};
    SpriteComponent* mScreenBackground{};
    TextSpriteComponent* mScreenTitle{};
    MeshRendering mMeshRendering;
    std::vector<ActorHandle> mRenderedObjects;
    detail::SceneCharacters mCharacters{*this};
    InteractionList mInteractions;
    std::map<std::string, std::unique_ptr<Prefab>> mCollectibles;
    std::vector<std::unique_ptr<Prefab>> mStaticBodies;
    std::shared_ptr<Inventory> mInventory;
    float mFullHint{};
    struct PendingDrop
    {
        std::string pool;
        Vector3 position;
        Vector3 fallback;
        std::string phase;
        int attempts{};
    };
    std::map<uint64_t, PendingDrop> mPendingDrops;
    std::map<std::string, PlacementDesc> mDropPlacements;
    std::map<std::string, std::string> mDropSources;
    std::map<std::string, DropProgress> mDropProgress;
    std::set<uint64_t> mCarriers;
    bool mDropFailed{};
    std::optional<Vector3> FindDropPosition(const Vector3& p, const Vector3& fallback) const;
    void PlaceDrops();
    std::set<std::string> mCollected;
    std::map<std::string, InteractionSpec> mObjectInteractions;
    void BindCollectible(std::unique_ptr<Prefab> body, const PlacementDesc& item, const InteractionSpec& spec);
    void BindPlacement(Prefab& body, const std::string& target, const InteractionSpec& spec,
                       const std::string& type, EventSource source);
    std::map<std::string, std::function<void(Prefab&)>> mNPCInteractions;
    ReloadFactory mReload;
    std::unique_ptr<SceneEnvironment> mEnvironment;
    bool ReadPlayerGauge(const HudGaugeSource& source, HudGauge& gauge);
    void UpdateHud();
    HudBindings mHud;
    ActorHud mActorHud{mHud};
    std::optional<HudLayoutDesc> mCodeHud;
    std::unique_ptr<DialogueController> mDialogue;
    TargetHandle mDialogueSpeaker;
    bool mFootstepsPaused{};
    bool mNeedsDialogueBox{};
    bool mDialogueVisibleInLayout{};
    void SyncStandardHud(const HudLayoutDesc& layout);
    void SyncPlayerDialogue();
    toy::MessageBoxActor* mHudSample{};
    toy::Actor* mHudImageActor{};
    std::vector<toy::NineSliceSpriteComponent*> mHudSprites;
    toy::Application* mApp{};
    toy::CameraHandle mPausedCamera{};
    toy::CameraHandle mFixedCamera;
    void BindCaptureTargets();
    void BindParticles(std::shared_ptr<const ParticleCatalog> particles);
    ResolvedSceneCharacters ResolveCharacters(const SceneDefinitionResolver& resolver,
        std::shared_ptr<const ParticleCatalog> particles, SceneLayoutReferences& references);
    SceneObjects ResolveObjects(const SceneDefinitionResolver& resolver, const ParticleCatalog& particles,
                                SceneLayoutReferences& references) const;
    void InstallObjects(SceneObjects definitions);
    void ClearAutomaticObjects();
    std::shared_ptr<const ParticleCatalog> mParticles{std::make_shared<const ParticleCatalog>()};
    struct TimedParticle { std::unique_ptr<StandaloneActor> actor; float remaining; };
    std::vector<TimedParticle> mTimedParticles;
    void UpdateParticles(float deltaTime);
    std::vector<ActorHandle> mActors;

    // シーン開始時に4フェーズを順番に呼ぶ（Init() から呼ばれる。派生Sceneは
    // このメソッド自体ではなく、上記の4フェーズを override する）
    void InitScene(const SceneDefinitionResolver& resolver);
    void BindMeshRendering();
    void InitEnvironment(const SceneDefinitionResolver& resolver);
    void InitWorld(const SceneDefinitionResolver& resolver);

    // Scene 終了時の一括破棄
    void DestroyAllActors();
    
    std::unordered_map<const Vector3*, PreviewTarget> mPreviewTargets;
    struct PlacedInstance
    {
        ActorHandle actor;
        TargetHandle prefab;
    };
    std::map<std::string, PlacedInstance> mPlaced;
    void BindInstance(const PlacementDesc& item, ActorHandle actor, TargetHandle prefab = {});
    RequestChangeFn mRequestChange;
    std::unique_ptr<ProjectDefaults> mStandaloneDefaults;
    class GameFlow* mFlow{};
    std::string mSceneID;
    bool mRegistered{};
    void EmitHudEvent(const std::string& event);
    bool OpenHudMenu(const InputState& input);
    struct RegisteredMenu
    {
        MenuDesc desc;
        MenuHandler handler;
        UIScreen* screen{};
        bool file{};
    };
    struct MenuProvider
    {
        MenuContentProvider content;
        MenuSelection select;
    };
    std::map<std::string, RegisteredMenu> mMenus;
    std::map<std::string, MenuProvider> mMenuProviders;
    std::set<std::string> mMenuRoots;
    void LoadMenus(std::set<std::string> roots, const HudLayoutDesc* replace = nullptr);
    void CloseMenus();
    bool ShowMenu(const std::string& id, const UILayout* placement);
    MenuAction BindMenuAction(const MenuItemDesc& item, const std::string& id, bool pause, MenuHandler handler = {});
    std::vector<MenuAction> PauseActions(const std::string& id);
    ConfirmDialogActor& MenuConfirmation();
    ConfirmDialogActor* mMenuConfirm{};

    ChoiceListActor* mResultMenu{};
};

} // namespace toy::kit
