# Prefab で NPC / プレイヤーを作る手順（ToyKit）

`toy::Actor` を直接継承するのではなく、`toy::kit::Prefab` 派生オブジェクトを
ゲーム側クラスが**メンバとして持つ**（コンポジション）のが ToyKit の基本方針。
関連: [actor-lifecycle.md](actor-lifecycle.md)

---

## 1. 全体像

```
Agent<TPrefab>
  ├─ TPrefab（Character / Projectile / StaticObject）
  └─ IBehavior（省略可）
```

- **Prefab** は位置・向き・衝突通知などを提供する身体の基底です。`Character` は HP や移動、戦闘の機能も持ちます。

- **IBehavior** は「行動」。`OnStart`/`OnUpdate`/`OnInput`/`OnCollision` のフックを持ち、
  `Prefab&` 越しに動く。Prefab を継承せずに差し替えできる。
- 身体と単一の行動は [`Agent<TPrefab>`](../reference/toykit/03-kit-behavior.md#使用例) が束ねる。StateGraph を使う場合は `CharacterRuntime` が担当する。
  **新しいキャラを追加するとき、まず「CharacterDesc と Character Designer で表せないか」を検討する。**

### どれを使うか迷ったら

| ケース | 選択肢 |
|---|---|
| 同じ体で「近づいたら追いかけてくる」等、既存の汎用 IBehavior で表現できる敵が複数いる | `Agent<Character>` + 既存の `IBehavior`（例: `ChaseBehavior`） |
| 敵固有の行動だが、他の敵とは体だけ違って行動ロジックは同じ | `Agent<Character>` + 新規の専用 `IBehavior`（複数体で使うなら ToyKit 側へ） |
| ゲーム固有の入力や通知処理（Scene に Signal を出す等） | `Agent<Character>` + ゲーム側専用の `IBehavior`（.cpp ローカル可） |
| メッシュ+コライダーを置くだけ（動かない） | `toy::kit::StaticObject` を直接使う（Behavior もラッパークラスも不要） |

---

## 2. Prefab の種類（用途で選ぶ）

| Prefab | 用途 | Desc |
|---|---|---|
| `Character` | 人間・動物・モンスターに共通の身体。ロックオン戦闘・Free/Locked切換え・索敵はオプトイン | `CharacterCreateInfo` |
| `Projectile` | 魔法弾・回復エフェクト等、寿命付きの一発エフェクト | `ProjectileCreateInfo` |
| `StaticObject` | 建物・岩・家具など、メッシュ+コライダーだけの動かない物 | `StaticObjectDesc` |

新しい Prefab 型を増やすのは既存の身体で必要な機能を表現できない場合だけ（例: 脚を持たない乗り物）。
操作方式の違い（シューティング/格闘等）は Prefab ではなく IBehavior 側で吸収する。

### Desc の主なフィールド

キャラクターは C++ と JSON で共通の作品定義 `CharacterDesc` から、役割に応じた生成設定 `CharacterCreateInfo` を組み立てます。

- `CharacterCreateInfo` の基本設定は `model`（メッシュパス）, `scale`, `colliderOffset/Scale/Flags`,
  `useGravity`, `displayName`（頭上の名前ビルボード, 空なら非表示）, `candidateTexture`/`lockedTexture`（ロックオン用足元スプライト）
- 当たり判定の箱は、モデルの箱を `scale` × `colliderScale` 倍してから、`colliderOffset` × `scale` だけずらす。
  `colliderOffset` は元モデルの単位で指定し、`colliderScale` は掛からない（`CharacterCreateInfo` の攻撃判定も同じ）。
- `CharacterCreateInfo` の追加設定は `gravityAccel`/`jumpSpeed`, `enableLockOnCombat`（**プレイヤー操作キャラだけ true**。
  NPCはfalseのままにして、AIは IBehavior 側で索敵する）, `footstepSound`, `ambientSound`（常時ループ音）, `speechText`（吹き出し）
- `StaticObjectDesc`: `model`, `actorScale`/`meshScale`, `colliderFromMeshComponent`（頂点直接 or MeshComponent経由）

---

## 3. パターンA: 静止物を置くだけ（StaticObject）

Behavior もラッパークラスも不要。**1体だけなら** `StaticObjectPlacement` を組み立てて
`toy::kit::MakeStaticObject()` に渡すだけ（`StaticObjectPlacement.h`）。

```cpp
// OutdoorScene.cpp
void OutdoorScene::DeployHouse(const Vector3& pos)
{
    toy::kit::StaticObjectPlacement placement;
    placement.desc.model         = "house.gltf";
    placement.desc.actorScale    = 0.003f;
    placement.desc.colliderFlags = toy::C_WALL | toy::C_GROUND | toy::C_FOOT;
    placement.position = pos;
    placement.rotation  = Quaternion(Vector3::UnitY, Math::ToRadians(150.0f));

    mStaticObjects.push_back(toy::kit::MakeStaticObject(GetApp(), placement));
}
```

**複数体まとめて置く場合**は、procedural に1体ずつ`DeployXxx(pos)`を呼ぶループにせず、
`StaticObjectPlacement` の配列（＝データ）を組み立ててから `MakeStaticObjects()` に一括で渡す
（Scene構築のDesc化。設計方針16）。こうしておくと、この配列を後からJSON化したときに
Scene側のコードを一切変えずに済む。

```cpp
// FieldScene.cpp
void FieldScene::DeployBricks()
{
    toy::kit::StaticObjectDesc brickDesc;
    brickDesc.model         = "Field/brick.glb";
    brickDesc.actorScale    = 1.0f;
    brickDesc.colliderFlags = toy::C_GROUND | toy::C_WALL | toy::C_CEILING;

    std::vector<toy::kit::StaticObjectPlacement> placements;
    for (int i = 0; i < 8; ++i)
        for (int j = 0; j < 5; ++j)
            placements.push_back({ brickDesc, Vector3(-80 + 15 * j / 2 + 10 * i * 1.5, 20, 20 + 5 * j * 1.5) });

    for (auto& obj : toy::kit::MakeStaticObjects(GetApp(), placements))
    {
        mStaticObjects.push_back(std::move(obj));
    }
}
```

Scene 側は `std::vector<std::unique_ptr<toy::kit::StaticObject>> mStaticObjects;` として保持するだけで、
`Update()` を呼ぶ必要もない（動かないので）。

OniTaiji では非戦闘 NPC の配置も JSON の `npcs` に記述する。Player への参照は生成時にシーンから渡す。

---

## 4. パターンB: 標準 NPC を追跡させる

Character Designer で作った NPC の定義を読み込み、生成関数に渡します。

```cpp
#include "ToyKit.h"

toy::kit::character::NPCFactory MakeWolfFactory(
    const toy::AssetManager& assets, const toy::kit::CharacterDesc& wolf)
{
    auto resolver = toy::kit::runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), wolf);
    return toy::kit::character::MakeNPCFactory(ResolveCharacterTemplate(std::move(resolver), wolf));
}
```

手動で生成した場合は呼び出し側で所有し、`Update(dt)` を呼びます。

## 5. パターンC: 専用の IBehavior を書く（架空の Walker の例）

既存の汎用 Behavior で足りない場合は、ゲーム側 `.cpp` の無名namespace内にローカルな `IBehavior` を書く。
**他で使う予定がない限り ToyKit 側には昇格させない**（2人目の利用者が現れてから汎用化する）。

```cpp
#include "ToyKit.h"
#include "KitGameplay/MovementUtil.h"

// Walker.cpp
namespace {

class IdleWalkBehavior : public toy::kit::IBehavior
{
public:
    void OnStart(toy::kit::Prefab& body) override
    {
        mBody = &body;
        mFSM.Register(State::Idle, [this](float /*dt*/) {
            if (mFSM.IsEnterFrame()) mBody->CrossFadeAnimation(0, kAnimBlendSec);
            if (mFSM.GetTimer() > 10.0f) mFSM.To(State::Walk);
        });
        mFSM.Register(State::Walk, [this](float dt) {
            if (mFSM.IsEnterFrame()) { mBody->CrossFadeAnimation(1, kAnimBlendSec); PickRandomDirection(); }
            MoveForward(dt);
            if (mFSM.GetTimer() > 5.0f) mFSM.To(State::Idle);
        });
        mFSM.Start(State::Idle);
    }

    void OnUpdate(toy::kit::Prefab& /*body*/, float deltaTime) override { mFSM.Update(deltaTime); }

private:
    enum class State { Idle, Walk };
    static constexpr float kAnimBlendSec = 0.2f;
    void PickRandomDirection() { mMoveDir = toy::kit::PickRandomDirectionXZ(); toy::kit::FaceDirectionXZ(*mBody, mMoveDir); }
    void MoveForward(float dt) { toy::kit::MoveInDirectionXZ(*mBody, mMoveDir, mMoveSpeed, dt); }

    toy::kit::Prefab* mBody = nullptr;
    toy::kit::KitStateMachine<State> mFSM;
    Vector3 mMoveDir = Vector3::UnitZ;
    float mMoveSpeed = 3.0f;
};

} // namespace

std::unique_ptr<toy::kit::Agent<toy::kit::Character>> MakeWalker(
    toy::Application* app, const toy::kit::CharacterCreateInfo& desc, const Vector3& position)
{
    return toy::kit::MakeAgent(app, desc, std::make_unique<IdleWalkBehavior>(), position);
}
```

ポイント:
- `IBehavior` は `Prefab&` だけを見るので、`Character` 固有メソッドが必要なければ `static_cast` すら要らない。
- アニメーションのブレンドは **状態遷移の入口（`IsEnterFrame()`）でだけ**呼ぶ。同じ遷移先の再指定は再生位置を維持する。

---

## 6. パターンD: プレイヤーを操作する

標準のプレイヤーは `IScene::SpawnLayoutPlayer()` で生成します。[プレイヤーの生成・入力・更新例](character-workflow.md)を参照してください。

[プレイヤーのカメラ接続](../../ToyKit/src/KitCharacter/Control/Player.cpp)では `OnPlayModeChanged` を購読し、自由移動時は Orbit、ロックオン時は Follow にカメラを切り替えます。ゲーム固有の入力処理は `IBehavior::OnInput` に実装できます。

## 7. Scene への組み込み

[FieldScene](../../Game/OniTaiji/src/Field/FieldScene.cpp) では `SpawnCharacters()` でプレイヤーを生成し、`SetPlayer` で Agent を渡します。ToyKit が所有と入力転送、更新を担当します。

[ToyKit](../../ToyKit/src/KitScene/SceneCharacters.cpp) は Studio から自動登録した NPC・仲間・敵を Layout に従って生成します。`IScene::Tick` でゲーム側の更新後に各 Agent を更新し、`UnloadScene` の前に破棄します。独自の Agent 生成関数を `RegisterNPC`、`RegisterCompanion`、`RegisterEnemy` に渡した場合も同じ管理を利用できます。

[非戦闘 NPC の定義例](../examples/onitaiji-npc.md#非戦闘-npc-の-noriko) も参照。

寿命が尽きるオブジェクト（`Projectile` 等）は `IsExpired()` を持たせ、
`std::erase_if(container, [](auto& o){ return o->IsExpired(); })` で毎フレーム掃除する。

### 前方宣言だけで `unique_ptr` メンバを持つ場合の注意

ヘッダで `class MyPlayer;` のように前方宣言し `std::unique_ptr<MyPlayer> mPlayer;` を持つ場合、
**コンストラクタ・デストラクタは必ず `.cpp` 側で out-of-line 定義する**
（ヘッダにインラインで `= default;` と書くと、他の翻訳単位が暗黙にデストラクタを実体化しようとして
「incomplete type」エラーになる）。

```cpp
// FieldScene.h
FieldScene();
~FieldScene() override; // 宣言のみ

// FieldScene.cpp（MyPlayer等の完全な型が見える場所）
FieldScene::FieldScene() {}
FieldScene::~FieldScene() = default;
```

---

## 8. 新しいキャラクターを追加するとき

1. Character Designer でモデル、当たり判定、地面への姿勢追従を設定します。
2. 役割を選び、Behavior Designer で行動を設定します。標準の行動で足りない場合は [Action の組み合わせ](../examples/onitaiji-npc.md)を検討します。
3. Test Character で動きを確認し、Layout に配置します。プレイヤーは `SpawnCharacters()` で生成します。

## 接地時刻に合わせた足音

`Character::SetFootstepContacts` にクリップ番号と左右の接地時刻の組を渡す。時刻は一周期を 0 以上 1 未満で表す。指定したクリップの接地点を通過し、接地して水平移動している場合に一度だけ鳴る。会話やメニューで停止した音は次の接地まで再生しない。

```cpp
body.SetFootstepContacts({{runClip, {.33f, .83f}}, {walkClip, {.5f, 0.f}}});
```

キャラクターの `footstepSound` と正の `footstepVolume` が必要。第2引数の関数を指定すると、ワールド座標と足番号（左 0、右 1）からマウント名を含む音源パスを選べる。省略時は定義の音源を使う。接地時刻の登録がないキャラクターでは移動中の連続再生を使う。
