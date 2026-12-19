# OniTaiji でキャラクター JSON を読み込み、シーンに配置する

[作品別の資料](README.md) · [Character Designer の操作](../toykit/designers/character.md) · [KitCharacter リファレンス](../reference/toykit/05-kit-character.md)

Character Designer で Cactoro の行動を変えると、ゲームのどこに反映されるのか。通常フィールドの Cactoro を例に、配置データから生成関数をたどる。次に、同じ仕組みを使う NPC の Noriko と、専用の操作を持つプレイヤーの Toby を見ていく。

## 変更したい内容からファイルを探す

| 変更したいこと | 編集する場所 | 反映のタイミング |
|---|---|---|
| Cactoro を徘徊から待機に変える | [Cactoro.json](../../Game/OniTaiji/Studio/Characters/Cactoro.json) の `behavior.routine` | 次にその個体を生成するとき |
| Cactoro の出現位置や再出現までの時間を変える | [Field/Layout.json](../../Game/OniTaiji/Studio/Scenes/Field/Layout.json) の `spawners` | シーンを読み直すとき |
| Noriko をもう1人配置する | 同じシーンの `npcs` | シーンを読み直すとき |
| Toby のジャンプモーションを変える | [Toby.json](../../Game/OniTaiji/Studio/Characters/Toby.json) の `player.motions.jump` | プレイヤーを生成するとき |
| Toby の魔法や入力の組み合わせを変える | [OnitaijiPlayer.cpp](../../Game/OniTaiji/Actors/OnitaijiPlayer.cpp) の `PlayerControlBehavior` と `PlayerCombat` | 再ビルド後 |

**すでに生成された個体は、JSON を保存してもその場では変わらない。** 確実に確認するには、保存後に対象のシーンを読み直す。開発中は Designer とゲームの両方をリポジトリのルートから起動すると、同じファイルを参照できる。ビルド先から起動する場合は [PrepareRun](../setup/README.md) でアセットを反映する。

## 1. 配置の type、定義の id、役割の role を区別する

[GameApp のコンストラクタ](../../Game/OniTaiji/GameApp.cpp) がアセットの基準ディレクトリを設定する。

```cpp
toy::kit::StudioPaths::MountProject(*GetAssetManager(), "Game/OniTaiji");
```

以下は [Field/Layout.json](../../Game/OniTaiji/Studio/Scenes/Field/Layout.json) から、プレイヤー、NPC 1人、敵の出現地点1か所を抜き出した例。座標や向きはシーンが持つ。

```json
{
  "player": { "position": [0, 30, 0], "yaw": 180 },
  "npcs": [
    { "type": "Noriko", "position": [-30, 3, 10] }
  ],
  "spawners": [
    {
      "type": "Cactoro",
      "points": [{ "onTop": true, "position": [-14, 0, -8] }],
      "respawnDelaySec": 15
    }
  ]
}
```

同じ Cactoro について、[Characters/Cactoro.json](../../Game/OniTaiji/Studio/Characters/Cactoro.json) は次の情報を持つ。ここでは身体や外見などを省略した。

```json
{
  "id": "Cactoro",
  "role": "Enemy",
  "behavior": { "routine": "Wander", "trigger": "OnSight" }
}
```

| 項目 | 誰が使うか | Cactoro の例 |
|---|---|---|
| シーンの `type` | シーンが登録済みの生成関数を探す | `"Cactoro"` から Cactoro.json 用の生成関数を選ぶ |
| 定義の `id` | `LoadCharacter` がファイル名と照合する | `Cactoro.json` の ID は `"Cactoro"` |
| 定義の `role` | Designer がテスト方法を、フィールドが登録先を選ぶ | `"Enemy"` なら標準の敵 AI を試せる |

**自動登録では配置の type、定義の id、ファイル名の拡張子を除いた部分を一致させる。** Role が Enemy なら `spawners`、NPC なら `npcs`、Companion なら `companions` に配置する。Player と None は候補から除外する。Role を変更しても既存の配置は自動変換されない。移行する場合は、元の配置を削除して新しい Role のメニューから追加する。

## 2. シーンの初期化順を追う

[IScene::InitScene](../../ToyKit/src/KitScene/IScene.cpp) は次の順で処理する。

1. `DefineEnvironment()` で環境を設定する。
2. `DefineWorld()` で種類名と生成関数を登録し、その直後に ToyKit が配置データを自動で読み込む。この段階で地形上の静的オブジェクトを配置する。
3. `SpawnCharacters()` でプレイヤーを生成し、シーンの初期位置と向きを適用する。
4. 読み込んだ配置の `npcs`、`companions`、`spawners` の順に、種類名に対応する登録関数を呼ぶ。
5. `DefineUI()` でシーンの UI を作る。

プレイヤーを先に作る理由は、NPC の追従・逃走先や敵の反撃先の候補として 登録済みの本体を渡すため。[SceneCharacters](../../ToyKit/src/KitScene/SceneCharacters.cpp) がこの受け渡しを担当する。

[ToyKit の自動登録処理](../../ToyKit/src/KitScene/SceneCharacters.cpp) は Studio/Characters を調べ、Role に応じた生成関数を登録する。メッシュは生成時に読み込む。[雪原](../../Game/OniTaiji/Scenes/SnowScene.cpp) でも同じ候補を使い、配置は [Snow/Layout.json](../../Game/OniTaiji/Studio/Scenes/Snow/Layout.json) に分けて保存する。

## 3. Cactoro が1体出現するまで

```text
Field/Layout.json の spawners[].type = "Cactoro"
  → IScene::SpawnEnemies
  → FieldSceneBase::ConfigureEnemySpawner
  → 出現地点の地面の高さを取得
  → MakeEnemyFactory が返した生成関数(app, pos, player)
      → LoadCharacter(*app, "Studio/Characters/Cactoro.json")
      → CreateEnemy(c, app, pos, player, factory)
  → 敵のグループに追加
```

### JSON から CharacterData を取得する

自動登録では `EnemyTargeting::PlayerTeam` を指定して Player と Ninja を索敵し、生成のたびに Role が Enemy か確認する。既定の `EnemyTargeting::Fixed` や下記の手動生成例では、渡した対象を固定して使う。手動登録用の例として残した [FieldEnemies.cpp](character-factories/FieldEnemies.cpp) の `MakeCactoro` を簡略化すると、次の処理になる。

```cpp
using namespace toy::kit::character;

std::unique_ptr<Agent<Character>> MakeCactoro(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target)
{
    const auto loaded = LoadCharacter(*app, "Studio/Characters/Cactoro.json");
    if (!loaded) return nullptr;
    return CreateEnemy(*loaded, app, pos, target);
}
```

[LoadCharacter](../../ToyKit/src/KitCharacter/CharacterFactory.cpp) の戻り値は `std::optional<CharacterData>`。次の確認を通ると `*loaded` から定義を取得できる。

- 引数が Assets からの相対パスで、拡張子が `.json` である。
- [ReadCharacter](../../ToyKit/src/KitCharacter/CharacterFile.cpp) がバージョンに応じて定義を読み、必須項目や数値の範囲を検証できる。
- ファイル名から拡張子を除いた文字列が `id` と一致し、モデルが存在する。
- AssetManager でモデルを取得でき、必要なモーション番号がクリップ数の範囲内にある。

失敗時はパスと理由を標準エラーに出し、`std::nullopt` を返す。生成関数はその場合に `nullptr` を返す。

### 標準の行動を組み立てる

`CreateEnemy` は `c.behavior.standard` から通常行動と戦闘開始条件を取り出す。身体に敵チームと被弾判定を設定し、標準では [BuildCombatBehavior](../../ToyKit/src/KitCharacter/Routines.cpp) で AI を組み立て、固定対象またはプレイヤー陣営の索敵を設定する。

| 定義 | 通常行動 | 戦闘開始条件 |
|---|---|---|
| [Cactoro](../../Game/OniTaiji/Studio/Characters/Cactoro.json) | Wander（徘徊） | OnSight（発見時） |
| [Bunny](../../Game/OniTaiji/Studio/Characters/Bunny.json) | Flee（逃走） | OnDamage（被弾時） |
| [Dino](../../Game/OniTaiji/Studio/Characters/Dino.json)・[Orc](../../Game/OniTaiji/Studio/Characters/Orc.json) | Idle（待機） | OnSight（発見時） |

たとえば Cactoro を見張り役にするには、Designer の **Parameters → Standard Behavior** で Routine を Idle にし、Start combat は OnSight のまま保存する。出現時は待機し、Player または Ninja を発見すると戦闘に入る。特定の個体だけ設定を上書きする場合や独自 AI を使う場合は [KitCharacter の生成 API](../reference/toykit/05-kit-character.md) を参照。

### 出現と再出現を管理する

[FieldSceneBase::ConfigureEnemySpawner](../../Game/OniTaiji/Scenes/FieldSceneBase.cpp) はスポーナー設定のコピーに難易度設定を適用する。出現地点ごとに地面の高さを調べ、Y 座標を地面の高さ + 0.2 に合わせてから生成関数を呼ぶ。再出現時も同じ関数を通るため、再びキャラクター JSON を読み込む。

地面を取得できない場合は生成を見送り、後の更新で再試行する。生成関数が `nullptr` を返した場合は、そのスポーナーでの生成関数の呼び出しをシーン再読み込みまで止める。定義を修正したらシーンを読み直す。

## 4. Noriko は配置1件につき1人生成する

`MakeNPCFactory` は Role が NPC か確認する。手動登録用の [MakeNoriko](character-factories/FieldNPCs.cpp) も読み込み手順は同じ。最後に `CreateNPC` を呼ぶ。

```cpp
const auto loaded = toy::kit::character::LoadCharacter(*app, "Studio/Characters/Noriko.json");
if (!loaded) return nullptr;
return toy::kit::character::CreateNPC(*loaded, app, pos, target);
```

[Noriko.json](../../Game/OniTaiji/Studio/Characters/Noriko.json) の Routine は Flee。`CreateNPC` は `Character` に逃走用の `FleeBehavior` を組み合わせ、プレイヤーを対象に設定する。Idle を選ぶと待機する。

通常フィールドには `type: Noriko` の配置が2件あるため、同じ定義から2人生成される。それぞれに `PlaceCharacter` で位置、回転、指定があればスケールを適用し、ToyKit が保持する。片方の位置だけを変えたい場合はシーンの該当する配置を編集する。

## 5. Toby は専用の操作を渡して生成する

[FieldSceneBase::SpawnCharacters](../../Game/OniTaiji/Scenes/FieldSceneBase.cpp) は Layout の `player.type` を読み、省略時は Toby を使う。別のモデルには combat と専用技のクリップ互換性が必要になる。

```cpp
    mPlayer = SpawnLayoutPlayer("Toby", {
        .requiresCombat = true,
        .fallbackPlacement = {Vector3(0, 30, 0), Quaternion(Vector3::UnitY, Math::ToRadians(180.f))},
        .behavior = [this](const auto& control, toy::kit::CharacterDesc&) {
            auto combat = std::make_shared<PlayerCombat>(GetApp(), control.motions);
            mCombat = combat;
            return std::make_unique<PlayerControlBehavior>(std::move(combat));
        }
    });
```

`behavior` を省略すると Designer と同じ標準操作になる。足音は Designer の Appearance で設定し、`footstepSound` に保存する。

| 機能 | Designer の Player テスト | OniTaiji |
|---|---|---|
| 身体・基本モーションの定義 | 編集中の CharacterData | Toby.json |
| 移動・ロックオン・カメラ切り替え | ToyKit | ToyKit |
| ボタン入力の解釈 | StandardPlayerBehavior | PlayerControlBehavior |
| 通常攻撃 | X | L2 を押しながら B |
| 魔法・MP・HUD・死亡時の遷移 | 対象外 | ゲーム側で実装 |

生成後、ゲーム側で初期の向きを設定し、シーンに `player` があればその配置を適用する。Toby の読み込みに失敗した場合や、OniTaiji が必要とする `combat` がない場合はタイトル画面への遷移を要求する。

### 標準操作に技を一つ追加する

[StandardPlayerBehavior](../../ToyKit/include/KitCharacter/Behavior/StandardPlayerBehavior.h) を継承して `TryAction` を上書きすると、移動、ジャンプ、対象選択、被弾、死亡処理がそのまま使える。
次は戦闘設定のあるキャラクターに Y で踏み込む攻撃を追加し、X の標準攻撃も残す例。

```cpp
class HeroBehavior final : public toy::kit::character::StandardPlayerBehavior
{
public:
    using StandardPlayerBehavior::StandardPlayerBehavior;

    bool TryAction(const toy::InputState& input) override
    {
        if (!input.Pressed(toy::Button::Y))
            return StandardPlayerBehavior::TryAction(input);

        mBody->PlayAttack(mMotions.attack, mMotions.idle, {0.30f, 0.55f, 3.0f, 2.5f});
        return true;
    }
};

// IScene::SpawnCharacters() で定義を選び、独自の操作を渡す。
auto* hero = SpawnLayoutPlayer("Toby", {
    .requiresCombat = true,
    .behavior = [](const auto& control, toy::kit::CharacterDesc&) {
        return std::make_unique<HeroBehavior>(control.motions, true);
    }});
```

`TryAction` は操作可能で単発アニメーション中ではなく、ジャンプ処理後の上下速度がゼロのときに呼ばれる。
技を開始して true を返すと、そのフレームは待機・移動モーションで上書きされない。
コンストラクタの第2引数は標準の X 攻撃を有効にするかどうかを指定する。

OniTaiji のように入力の順序も変えるときは `OnInput` を上書きし、[PlayerControls.h](../../ToyKit/include/KitCharacter/Control/PlayerControls.h) の
`PlayPlayerMovement` と `SelectPlayerTarget` を必要な順で呼ぶ。[PlayerActions.h](../../Game/OniTaiji/Actors/PlayerActions.h) に L2 と B の組み合わせ、詠唱と発動待ちの管理がある。
追加の初期化は `OnPlayerStart` で行う。通常被弾時の `OnHit` と死亡時の `OnDefeated` は独立して上書きできる。
標準の死亡演出を残す場合は派生側で予約を取り消してから `StandardPlayerBehavior::OnDefeated()` を呼ぶ。

## 6. 生成した後の入力と更新

[FieldSceneBase](../../Game/OniTaiji/Scenes/FieldSceneBase.cpp) が `SpawnLayoutPlayer` を呼び、ToyKit が入力と更新を担当する。

- `IScene::ProcessInput(input)` は師匠との会話を開始したフレームを除き、Agent に入力を渡す。移動やカメラのコンポーネントはエンジンからも入力を受ける。
- `IScene::Tick` はプレイヤー、シーンの `Update(dt)`、NPC、仲間、敵グループの順で更新する。
- 敵の更新ではスポーナーも進める。移動できない間や単発モーションの再生中は AI の判断を止め、被弾や攻撃のモーションを維持する。

## 7. Designer で作ったキャラクターを追加する

同じ種類をもう1体置く場合は、登録済みの種類を Scene Viewer で選べばよい。別の ID として追加する場合は次の手順を使う。

1. **Character Designer** で既存の定義を **Save As** し、新しい ID と Role、標準行動を設定して保存する。**Test Character** で動作を確認する。
2. 通常フィールドか雪原で開発者モードを有効にして **F10** を押す。ゲーム起動中に定義を追加した場合は **Refresh Assets** で候補を更新する。編集中の配置と生成済みの個体はそのまま残る。
3. **+ Spawn**（Enemy）、**+ Companion**、**+ NPC** から ID を選ぶ。候補にカーソルを合わせると表示名を確認できる。
4. 位置を調整し、**Save JSON + restart** でシーンを保存する。定義だけを変更した場合は、編集中の配置を保存してから **Reload** でシーンを読み直す。
5. **F5** で索敵範囲を確認する。

候補に出ないときは Designer とゲームの Assets の場所、ID、Role、モデルのパスを確認する。参照先がない配置には **!** が付き、保存しても配置情報は残る。シーン読み込み時は `Unregistered layout type` をログに出し、その配置の生成をスキップする。

### 特定の ID に独自の生成処理を使う

対象シーンの `DefineWorld()` で、自動登録より前に手動登録する。例えば [手動生成の作例](character-factories/) の FieldEnemies.cpp と FieldEnemies.h をゲームの Actors にコピーし、`../Actors/FieldEnemies.h` をインクルードして、次のように書く。

```cpp
RegisterEnemy("Cactoro", MakeCactoro);
```

この場合は Cactoro だけが手動登録した関数を使う。**Refresh Assets** でもその登録を維持する。NPC の場合は `RegisterNPC` を使う。独自の AI を追加する場合にこの方法を使い、標準動作だけなら JSON の保存と配置で完結する。

詳しい追加例は [新しい敵・NPC の登録](onitaiji-npc.md)、専用操作の実装は [OnitaijiPlayer の構成](onitaiji-player.md) を参照。

## 味方の Ninja

[Ninja.json](../../Game/OniTaiji/Studio/Characters/Ninja.json) の Role は `Companion`。ToyKit が `MakeCompanionFactory` で登録し、Field の `companions` から生成する。個別の ID 判定は不要。追従・索敵・帰還は [ToyKit の Companion](../../ToyKit/src/KitCharacter/Companion.cpp) を使う。

Ninja はリーダーから 4 m を超えると走り出し、2 m で止まる。戦闘中に 20 m を超えて離れたら 4 m 以内に戻るまで索敵を休む。視界、攻撃、戦闘スタイル、距離、反撃先の変更間隔は [Character Designer](../toykit/designers/character.md) で調整できる。
