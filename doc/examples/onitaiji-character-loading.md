# OniTaiji でキャラクター JSON を読み込み、シーンに配置する

[作品別の資料](README.md) · [Character Designer の操作](../toykit/designers/character.md) · [KitCharacter リファレンス](../reference/toykit/05-kit-character.md)

Character Designer で Cactoro の行動を変えると、ゲームのどこに反映されるのか。通常フィールドの Cactoro を例に、配置データから生成関数をたどる。次に、同じ仕組みを使う NPC の Noriko と、専用の操作を持つプレイヤーの Momotaro を見ていく。

> Phase 14.1 / 14.2 で NPC と Enemy の生成・行動定義が変わった。以下の旧 Agent や routine、trigger の例は移行前の記録。現行の設定は [NPC と Enemy を編集する](onitaiji-npc.md) を参照。

## 変更したい内容からファイルを探す

| 変更したいこと | 編集する場所 | 反映のタイミング |
|---|---|---|
| Cactoro を徘徊から待機に変える | Behavior Designer の Patrol で ToyKit.Idle を選び Save overrides | 次にその個体を生成するとき |
| Cactoro の出現位置や再出現までの時間を変える | [Field/Layout.json](../../Game/OniTaiji/KitGear/Scenes/Field/Layout.json) の `spawners` | シーンを読み直すとき |
| Noriko をもう1人配置する | 同じシーンの `npcs` | シーンを読み直すとき |
| Momotaro のジャンプモーションを変える | [Momotaro.json](../../Game/OniTaiji/KitGear/Characters/Momotaro.json) の `player.motions.jump` | プレイヤーを生成するとき |
| Momotaro の魔法や入力の組み合わせを変える | [Momotaro.cpp](../../Game/OniTaiji/src/Momotaro.cpp) の各 Action と [MomotaroBehavior.cpp](../../Game/OniTaiji/src/MomotaroBehavior.cpp) | 再ビルド後 |

**すでに生成された個体は、JSON を保存してもその場では変わらない。** 確実に確認するには、保存後に対象のシーンを読み直す。開発中は Designer とゲームの両方をリポジトリのルートから起動すると、同じファイルを参照できる。ビルド先から起動する場合は [PrepareRun](../setup/README.md) でアセットを反映する。

## 1. 配置の type、定義の id、役割の role を区別する

[Entry.h](../../Game/OniTaiji/Entry.h) は Studio の入口で、ゲームの C++ 実装は `src` にまとめている。[GameApp.h](../../Game/OniTaiji/src/GameApp.h) でプロジェクト名 `OniTaiji` を渡すと、[GameApplication](../../ToyKit/src/KitCore/GameApplication.cpp) が次のようにアセットの基準ディレクトリを設定する。

```cpp
toy::kit::GearPaths::Mount(*GetAssetManager(), "Game/OniTaiji");
```

以下は [Field/Layout.json](../../Game/OniTaiji/KitGear/Scenes/Field/Layout.json) から、プレイヤー、NPC 1人、敵の出現地点1か所を抜き出した例。座標や向きはシーンが持つ。

```json
{
  "player": { "position": [0, 30, 0], "rotation": [0, 1, 0, 0] },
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

同じ Cactoro について、[Characters/Cactoro.json](../../Game/OniTaiji/KitGear/Characters/Cactoro.json) は次の情報を持つ。ここでは身体や外見などを省略した。

```json
{
  "id": "Cactoro",
  "role": "Enemy"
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

[ToyKit の自動登録処理](../../ToyKit/src/KitScene/SceneCharacters.cpp) は KitGear/Characters を調べ、Role に応じた生成関数を登録する。メッシュは生成時に読み込む。[雪原](../../Game/OniTaiji/src/SnowScene.cpp) でも同じ候補を使い、配置は [Snow/Layout.json](../../Game/OniTaiji/KitGear/Scenes/Snow/Layout.json) に分けて保存する。

## 3. Cactoro が1体出現するまで

```text
Field/Layout.json の spawners[].type = "Cactoro"
  → IScene::SpawnEnemies
  → FieldSceneBase::ConfigureEnemySpawner
  → 出現地点の地面の高さを取得
  → MakeEnemyFactory が返した生成関数(app, pos, player)
      → LoadCharacter(*app, "KitGear/Characters/Cactoro.json")
      → CreateEnemy(c, app, pos, player, factory)
  → 敵のグループに追加
```

### JSON から CharacterDesc を取得する

自動登録では `EnemyTargeting::PlayerTeam` を指定して Player と Ninja を索敵し、生成のたびに Role が Enemy か確認する。既定の `EnemyTargeting::Fixed` や下記の手動生成例では、渡した対象を固定して使う。手動登録用の例として残した [FieldEnemies.cpp](character-factories/FieldEnemies.cpp) の `MakeCactoro` を簡略化すると、次の処理になる。

```cpp
using namespace toy::kit::character;

std::unique_ptr<TypedAgent<Character>> MakeCactoro(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target)
{
    const auto loaded = LoadCharacter(*app, "KitGear/Characters/Cactoro.json");
    if (!loaded) return nullptr;
    return CreateEnemy(*loaded, app, pos, target);
}
```

[LoadCharacter](../../ToyKit/src/KitCharacter/CharacterFactory.cpp) の戻り値は `std::optional<CharacterDesc>`。次の確認を通ると `*loaded` から定義を取得できる。

- 引数が Assets からの相対パスで、拡張子が `.json` である。
- [ReadCharacter](../../ToyKit/src/KitCharacter/CharacterFile.cpp) がバージョンに応じて定義を読み、必須項目や数値の範囲を検証できる。
- ファイル名から拡張子を除いた文字列が `id` と一致し、モデルが存在する。
- AssetManager でモデルを取得でき、必要なモーション番号がクリップ数の範囲内にある。

失敗時はパスと理由を標準エラーに出し、`std::nullopt` を返す。生成関数はその場合に `nullptr` を返す。

### C++ のグラフから行動を組み立てる

Cactoro は Character ID に C++ から原本を割り当てるため、Character JSON の stateGraph は省略する。生成時に原本と保存済みの差分を合わせ、すべての状態が必要とする Action を装備する。[Cactoro の Agent 判定と帰還イベント](onitaiji-npc.md) を参照。

### 出現と再出現を管理する

[FieldSceneBase::ConfigureEnemySpawner](../../Game/OniTaiji/src/FieldSceneBase.cpp) はスポーナー設定のコピーに難易度設定を適用する。出現地点ごとに地面の高さを調べ、Y 座標を地面の高さ + 0.2 に合わせてから生成関数を呼ぶ。再出現時も同じ関数を通るため、再びキャラクター JSON を読み込む。

地面を取得できない場合は生成を見送り、後の更新で再試行する。生成関数が `nullptr` を返した場合は、そのスポーナーでの生成関数の呼び出しをシーン再読み込みまで止める。定義を修正したらシーンを読み直す。

## 4. Noriko は配置1件につき1人生成する

`MakeNPCFactory` は Role が NPC か確認する。手動登録用の [MakeNoriko](character-factories/FieldNPCs.cpp) も読み込み手順は同じ。最後に `CreateNPC` を呼ぶ。

```cpp
const auto loaded = toy::kit::character::LoadCharacter(*app, "KitGear/Characters/Noriko.json");
if (!loaded) return nullptr;
return toy::kit::character::CreateNPC(*loaded, app, pos, target);
```

[Noriko.json](../../Game/OniTaiji/KitGear/Characters/Noriko.json) の Routine は Flee。`CreateNPC` は `Character` に逃走用の `FleeBehavior` を組み合わせ、プレイヤーを対象に設定する。Idle を選ぶと待機する。

通常フィールドには `type: Noriko` の配置が2件あるため、同じ定義から2人生成される。それぞれに `PlaceCharacter` で位置、回転、指定があればスケールを適用し、ToyKit が保持する。片方の位置だけを変えたい場合はシーンの該当する配置を編集する。

## 5. Momotaro の状態と操作を結び付ける

[FieldSceneBase](../../Game/OniTaiji/src/FieldSceneBase.cpp) が `SpawnLayoutPlayer` で配置された Player を生成する。省略時は Momotaro を使う。`ConfigureRuntime` で登録した Behavior と Action を [Momotaro::RegisterStates](../../Game/OniTaiji/src/Momotaro.cpp) と Momotaro の定義に照らして検証する。別のモデルには combat と専用技のクリップ互換性が必要になる。

[MomotaroBehavior](../../Game/OniTaiji/src/MomotaroBehavior.cpp) が入力を解釈する。剣、火球、回復の具体的な処理は [Momotaro の実装](onitaiji-player.md) を参照。

## 6. 生成した後の入力と更新

[FieldSceneBase](../../Game/OniTaiji/src/FieldSceneBase.cpp) が `SpawnLayoutPlayer` を呼び、ToyKit が入力と更新を担当する。

- `IScene::ProcessInput(input)` は師匠との会話を開始したフレームを除き、CharacterRuntime に入力を渡す。Momotaro の移動は MomotaroBehavior が ToyKit.Move を要求して行う。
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

対象シーンの `DefineWorld()` で、自動登録より前に手動登録する。例えば [手動生成の作例](character-factories/) の FieldEnemies.cpp と FieldEnemies.h をゲームの `src` にコピーし、対象シーンの .cpp に `#include "FieldEnemies.h"` を追加して、次のように書く。

```cpp
RegisterEnemy("Cactoro", MakeCactoro);
```

この場合は Cactoro だけが手動登録した関数を使う。**Refresh Assets** でもその登録を維持する。NPC の場合は `RegisterNPC` を使う。独自の AI を追加する場合にこの方法を使い、標準動作だけなら JSON の保存と配置で完結する。

詳しい追加例は [新しい敵・NPC の登録](onitaiji-npc.md)、専用操作の実装は [Momotaro の構成](onitaiji-player.md) を参照。

## 味方の Ninja

[Ninja.json](../../Game/OniTaiji/KitGear/Characters/Ninja.json) の Role は `Companion`。ToyKit が `MakeCompanionFactory` で登録し、Field の `companions` から生成する。個別の ID 判定は不要。[StateGraph](../../Game/OniTaiji/KitGear/StateGraphs/Ninja.json) で Follow、Battle、Dead を切り替える。Follow は [FollowLeader.lua](../../ToyKit/Assets/Behaviors/FollowLeader.lua)、Battle は専用の [Ninja_Battle.lua](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Ninja_Battle.lua) を使う。Dead は C++ の ToyKit.Inactive。

リーダーの水平距離は ctx:trait("leaderDistance")、攻撃対象との距離は ctx:distance() で取得する。リーダー不在時は前者が -1 になり、その場で待機する。攻撃対象がいないときは後者が nil になる。

Ninja はリーダーから 4 m を超えると走り出し、2 m で止まる。戦闘中に 20 m を超えて離れたら 4 m 以内に戻るまで索敵を休む。停止・追従開始・合流・離脱は Behavior Designer の Follow → State parameters、視界、攻撃、戦闘スタイル、反撃先の変更間隔は [Character Designer](../toykit/designers/character.md) で調整できる。
