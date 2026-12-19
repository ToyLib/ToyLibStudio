# KitCharacter でゲームとCharacter Designerのキャラクター定義を共有する

[目次](README.md) · [OniTaiji で読み込みから配置までを追う](../../examples/onitaiji-character-loading.md) ・ [Character Designerの使い方](../../toykit/designers/character.md)

キャラクター定義は `CharacterData`、身体の生成設定は `CharacterDesc`、ゲーム内の身体は `Character` です。プレイヤー・敵・仲間・NPC は共通の `Agent<Character>` を使います。標準の `CreateNPC` は `MakeNPCDesc` で戦闘を無効にした身体を作り、シーンには `std::unique_ptr<IAgent>` を返します。ゲームと Character Designer の **Test Character** は同じ生成処理を呼びます。

| 決める内容 | 場所 |
|---|---|
| モデル、大きさ、向き、見た目、コライダー、モーション、HP、攻撃力、視界、役割、標準行動と調整値 | キャラクターJSON（Character Designer で編集） |
| 生成関数の選択、配置、標準設定の上書き、独自の行動 | ゲームのコード |
| 身体と行動を組み合わせて個体を生成する処理 | ToyKit の `CreatePlayer` / `CreateEnemy` / `CreateNPC` |
| 配置する種類、座標、敵の再出現までの時間 | シーン JSON（Scene Viewer で編集） |

| 役割 | 参照先 |
|---|---|
| `CharacterData` と JSON 入出力 | [CharacterFile.h](../../../ToyKit/include/KitCharacter/CharacterFile.h) |
| JSON の検証、保存、バックアップ | [CharacterFile.cpp](../../../ToyKit/src/KitCharacter/CharacterFile.cpp) |
| 定義の読み込み、敵・NPCの生成 | [CharacterFactory.cpp](../../../ToyKit/src/KitCharacter/CharacterFactory.cpp) |
| 行動パラメーターとモーションの対応 | [BehaviorData.h](../../../ToyKit/include/KitCharacter/BehaviorData.h)、[CharacterMotions.h](../../../ToyKit/include/KitCharacter/CharacterMotions.h) |
| 敵と仲間の初期姿勢、被弾・死亡 | [CharacterFactory.cpp](../../../ToyKit/src/KitCharacter/CharacterFactory.cpp) |
| 普段の行動（待機・徘徊・逃走・追跡） | [Routines.cpp](../../../ToyKit/src/KitCharacter/Routines.cpp) |
| 発見、戦闘中の遷移（追跡と攻撃・離脱・横移動） | [CombatBehavior.cpp](../../../ToyKit/src/KitCharacter/Behavior/CombatBehavior.cpp) |

## 1. ゲームとCharacter Designerの関係

両者が共有するのはキャラクターJSONの形式だけで、ゲームと Character Designer は互いのコードを参照しない。JSON（version 9）は表示設定も含めて1ファイルで完結するので、ゲーム側にモデルの登録は要らない。

`appearance` の `font` と `nameHeight` はネームボードのフォントと表示高さ、`candidateTexture` と `lockedTexture` はロックオン候補と確定時の画像を指定する。`appearance.fitToGroundPlane`（既定値 `true`）を有効にすると、両方のマークが地面より高く頭の高さ以下にある表示中の Plane / Ocean に頂点ごとに追従する。物理判定には影響しない。素材のパスを空文字にすると該当する表示を無効にできる。次の表示設定もファイルに保存する。

| 項目 | 値 | 初期値 |
|---|---|---|
| `fontSize` | 1〜256 の整数 | 40 |
| `nameColor` | RGB の配列。各成分は 0〜1 | `[1, 0, 0]` |
| `showHpOnNameBoard` | 敵の名前に HP を併記するか | `true` |

`vision` はプレイヤーのロックオンと敵・NPC の索敵に共通の設定。視野角 `fov` と最大距離 `distance` に加え、`nearDistance`（全方向の検知半径、0〜50）と `requireLOS`（壁や地面による遮蔽判定）を指定できる。検知対象のマスクはゲーム側で決める。

<a id="from-json"></a>
## 2. JSON から敵・NPC を組み立てて配置する

OniTaiji のCactoroを例に、**定義を読む → 行動を決める → 身体と行動を組み立てる → シーンに配置する** という順で見ていく。実行時はシーンが先に生成関数を登録し、配置や再出現が必要になった時点でその関数を呼ぶ。

### ① キャラクターの定義を読む

Character Designer で Cactoro を選んで **Save** を押すと、[Cactoro.json](../../../Game/OniTaiji/Studio/Characters/Cactoro.json) に保存される。生成関数の中で、`Studio/` で始まるパスを指定する。

```cpp
auto c = toy::kit::character::LoadCharacter(*app, "Studio/Characters/Cactoro.json");
if (!c) return nullptr;
```

成功すると `*c` から `CharacterData` を取り出せる。この時点ではまだ個体は生成されていない。

| 読み込んだ値 | 用途 |
|---|---|
| `c->id`、`c->name`、`c->model`、`c->appearance` | 識別、表示名、モデル、ネームボードやロックオン画像 |
| `c->body`、`c->fov`、`c->sight`、`c->nearDistance`、`c->requireLOS` | 体の当たり判定、視野角、索敵距離、全方向検知、遮蔽判定 |
| `c->motions` | 各動作で再生するクリップ |
| `c->hp`、`c->damage`、`c->attack` | HP、攻撃力、攻撃判定 |
| `c->behavior` | 標準行動が使う徘徊半径、逃走速度、戦闘中の確率など |

ファイル名と ID の不一致やモデルの欠落、無効なクリップ番号などは `LoadCharacter` がログに残し、`std::nullopt` を返す。OniTaiji はその個体の生成を見送り、敵の場合は該当するスポーナーでの生成をシーン再読込まで停止する。

### ② 標準行動を設定する

JSON の `role` は None / Player / NPC / Enemy / Companion のいずれか。ゲームは `c->role` を参照して生成方法を選べる。OniTaiji のフィールドは Role に応じて NPC、Enemy、Companion を自動登録する。既存の配置は Role を変更しても移動しない。戦闘能力は引き続き `combat` の有無で決まる。

`CharacterData::behavior` は保存用の `BehaviorData`。その中の `standard`（`RoutineData`）に JSON の `behavior.routine` と `behavior.trigger` が入る。敵の生成時にはこの2項目だけを上書きできる。

`MakeCombatBehaviorDesc` は敵と仲間の生成時に、定義と今回の行動指定から `CombatBehaviorDesc` を作る。徘徊半径は `wanderRadius`、戦闘終了距離は `disengageDistance`。JSON のキーは従来どおり `wanderRadius` と `combat.disengage`。

ゲームと Character Designer は現行の JSON v8 のみ読み込む。旧形式からの補完は行わない。

`Routine` は普段の行動を指定する。敵には `Idle`（待機）、`Wander`（徘徊）、`Flee`（逃走）を、NPC にはこの3種類に加えて `Chase`（非戦闘の追跡）を使える。敵にはさらに `CombatTrigger` で戦闘開始条件を指定する。

NPC の `Wander` は `wanderRadius` を使い、出現位置の周囲で待機と歩行を繰り返す。`Chase` は `chase` の `moveSpeed`、`stopRange`、`loseDistance`、`loseRangeMultiplier` を使う。対象は `CreateNPC` に渡した `target`。攻撃には移らない。

| OniTaiji の例 | 手動登録用の例 | 普段の行動 | 戦闘開始条件 |
|---|---|---|---|
| Cactoro | `MakeCactoro` | `Wander` | `OnSight`（発見時） |
| Bunny | `MakeBunny` | `Flee` | `OnDamage`（被弾時） |
| Dino | `MakeDino` | `Idle` | `OnSight` |
| Orc | `MakeOrc` | `Idle` | `OnSight` |
| Noriko | `MakeNoriko` | `Flee` | NPC のため指定なし |

戦闘に入らない敵には `CombatTrigger::None` を使う。`combat` がない定義に戦闘開始条件を指定すると、ToyKit は警告を出して戦闘を無効にする。行動の調整値は選んだ行動で使うものだけが効く。例えば、逃走速度を設定しても、それだけで逃走は始まらない。

### ③ 身体と行動を組み立てる

身体（Body）と行動（Behavior）をまとめた個体が `Agent`。生成関数にはアプリケーション `app`、出現位置 `pos`、追跡や逃走の対象 `target` を渡す。OniTaiji ではプレイヤーの身体が `target` になる。

**敵の例** — [FieldEnemies.cpp](../../examples/character-factories/FieldEnemies.cpp) のCactoroは、徘徊中に相手を発見すると戦闘に入る。

```cpp
std::unique_ptr<toy::kit::Agent<toy::kit::Character>> MakeCactoro(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target)
{
    using namespace toy::kit::character;
    auto c = LoadCharacter(*app, "Studio/Characters/Cactoro.json");
    if (!c) return nullptr;

    return CreateEnemy(*c, app, pos, target);
}
```

同じ `Cactoro.json` を使い、`Routine::Wander` を `Routine::Idle` に替えると、持ち場で待機する見張り役になる。[雪原の Dino と Orc](../../examples/character-factories/SnowEnemies.cpp) もこの組み合わせを使う。

**NPC の例** — [FieldNPCs.cpp](../../examples/character-factories/FieldNPCs.cpp) の Noriko は、相手を検知すると逃げる。

```cpp
std::unique_ptr<toy::kit::IAgent> MakeNoriko(
    toy::Application* app, const Vector3& pos, toy::kit::Prefab* target)
{
    using namespace toy::kit::character;
    auto c = LoadCharacter(*app, "Studio/Characters/Noriko.json");
    if (!c) return nullptr;

    return CreateNPC(*c, app, pos, target);
}
```

[CharacterFactory.cpp](../../../ToyKit/src/KitCharacter/CharacterFactory.cpp) は次のように定義と行動指定を組み合わせる。

| 呼び出し | 身体の設定 | 行動の設定 | 生成される個体 |
|---|---|---|---|
| `CreateEnemy` | `CharacterDesc` | `CombatBehaviorDesc` に平常時の行動、戦闘開始条件、モーション、性格を反映 | `MakeCombatAgent` → `Agent<Character>` |
| `CreateNPC` | `CharacterDesc` | `BuildNPCBehavior` で待機・徘徊・逃走・追跡を選択 | `MakeAgent` → `Agent<Character>` |

#### ゲーム固有の AI を渡す

`CreateEnemy(*c, app, pos, target, factory)` の最後に、`const CombatBehaviorDesc&` と `toy::kit::Prefab*` を受け取り `std::unique_ptr<toy::kit::IBehavior>` を返す関数を渡す。設定への参照は呼び出し中だけ有効。ターゲットは関数内で設定する。例として標準 AI の追跡速度だけを変更する場合は次のように書ける。

```cpp
// KitCharacter/Behavior/CombatBehavior.h をインクルードする。
auto enemy = CreateEnemy(*c, app, pos, target,
    [](CombatBehaviorDesc desc, toy::kit::Prefab* target) {
        desc.personality.moveSpeed *= 1.2f;
        auto ai = BuildCombatBehavior(desc);
        ai->SetTarget(target);
        return ai;
    });
```

初期姿勢・被弾・死亡の処理は共通の `MakeCombatAgent` が設定する。Designer は標準 AI を使う。ゲーム固有の差分はゲームで確認する。

### ④ 生成関数を登録し、シーンに配置する

[IScene](../../../ToyKit/src/KitScene/SceneCharacters.cpp) が `SpawnCharacters()` の直前に [ScanCharacters](../../../ToyKit/include/KitCharacter/CharacterCatalog.h) を実行し、Studio/Characters の定義を Role 別に登録する。Player は `Players()` の選択候補になり、None は対象外。独自の処理は `DefineWorld()` で同じ ID に手動登録する。**Refresh Assets** は自動登録の候補だけを更新する。

[Field/Layout.json](../../../Game/OniTaiji/Studio/Scenes/Field/Layout.json) の `spawners` には Cactoro、`npcs` には Noriko、`companions` には Ninja がある。[FieldSceneBase](../../../Game/OniTaiji/Scenes/FieldSceneBase.cpp) がプレイヤーを生成し、`SetPlayer` で Agent を渡す。

例えばCactoroをもう1体出すなら、シーン側に出現地点を追加する。すべてのCactoroの索敵距離を調整するなら、Character Designer で `Cactoro.json` を編集する。新しい種類を追加する手順は [OniTaiji の実践ガイド](../../examples/onitaiji-npc.md) を参照。

### 配置済み NPC に処理を追加する

`DefineWorld()` または `SpawnCharacters()` で `OnNPCSpawned("Master", [this](toy::kit::Prefab& body) { /* ... */ });` を登録する。自動登録または NPCFactory が返した個体ごとに位置、向き、倍率を適用してから呼ばれる。型ごとに最後の登録が有効。配置をすべて自前で処理する PlacementFactory には適用されない。

操作は `RegisterNPCInteraction` と `RegisterNPCTalk` のうち型ごとに最後の登録が有効。`OnNPCSpawned` と併用できる。[Star Relay](../../../Game/StarRelay/Scenes/RunScene.cpp) は `RegisterNPCInteraction` で星の受け渡しを登録する。

### Player を生成する

シーンでは `SpawnLayoutPlayer("Toby")` が定義の選択から所有までを行う。[Studio からの切り替え手順](../../toykit/character-workflow.md) を参照。

```cpp
using namespace toy::kit::character;
auto c = LoadCharacter(*app, "Studio/Characters/Toby.json");
if (!c) return nullptr;
return CreatePlayer(*c, app, {.position = pos});
```

[SetPlayer で登録](../../toykit/field.md#4-キャラクターを配置して操作とaiをつなぐ)するとシーンが入力と更新を担当する。ゲーム側が Agent を所有する場合は `SetCharacterPlayer` で本体を登録し、毎フレーム `ProcessInput(input)` と `Update(dt)` を呼ぶ。標準の操作は [Designer の Player テスト](../../toykit/designers/character.md#player) と共通。`MakePlayerDesc` はプレイヤーチーム、移動、カメラ、ロックオン設定を組み立てる。`CreatePlayer` はロック状態の通知を受けて Orbit / Follow カメラを切り替える。

Player のカメラの壁判定は `player.orbitWallCollision`（既定値 `true`）と `player.followWallCollision`（既定値 `false`）で個別に設定する。

Role が Player の場合は `player.motions` に idle / run / jump / lockOnMove / attack / hitReact / death を、`player.lockOn` に enabled / breakDistance（1〜100）/ lostGraceSec（0〜5秒）を保存する。従来の `motions` は AI 用。

[OniTaiji のプレイヤー](../../examples/onitaiji-player.md) は第4引数に独自の生成関数を渡す。引数は `const PlayerControlDesc&` と `CharacterDesc&`、戻り値は `std::unique_ptr<toy::kit::IBehavior>`。身体設定の変更は生成前に行い、必要なモーションは値で保持する。独自 Behavior は入力・初期姿勢・被弾処理も担当する。

## 3. コードだけで作る

JSONを使わない場合は `CharacterData` を直接組み立てる。Character Designer の **C++** タブから編集中の定義をコピーできる。**Include defaults** で既定値も出力できる。OniTaiji では各生成関数の JSON 読み込み行の下に手動設定例をコメントで記載している。

```cpp
toy::kit::character::CharacterData c;
c.id = "Dino";
c.name = "ディノ";
c.model = "ToyKit/Models/Monsters/Big/Dino.gltf";
c.hp = 30;
return CreateEnemy(c, {Routine::Idle, CombatTrigger::OnSight}, app, pos, target);
```

## 4. 別のゲームをCharacter Designerで編集する

`Game/<ゲーム名>/Studio/` を作成する。Designer でゲームを選ぶと不足している標準フォルダが作成される。一覧には `Studio/Characters/` 以下の `.json` をパス順に表示する。モデルは **New** または **Open Model...** から選び、同じモデルを複数の ID で利用できる。保存先は `Studio/Characters/<ID>.json`。操作は [Character Designer の使い方](../../toykit/designers/character.md) を参照。

ゲームごとの設定ファイルは不要。表示名はゲームのフォルダ名から決まり、AI テストの相手は **テスト相手** で選ぶ。見た目やモーションを引き継ぐ場合は、既存のキャラクターを **Save As** で複製する。

## Companion の生成と索敵

`CreateCompanion(c, app, position, leader)` に読み込み済みの定義とリーダーの Prefab 参照を渡す。ファイルから生成する場合は `MakeCompanionFactory(path)` が Role を確認する。リーダーと戦闘対象は別々の TargetHandle で保持する。

JSON v8 の Companion は combat と、通常行動 Idle・戦闘開始 OnSight を使用する。以下は [Ninja.json](../../../Game/OniTaiji/Studio/Characters/Ninja.json) の抜粋。

```json
{
  "role": "Companion",
  "companion": {
    "followDistance": 4.0,
    "stopDistance": 2.0,
    "maxLeaderDistance": 20.0,
    "returnDistance": 4.0
  },
  "targeting": {
    "policy": "Nearest",
    "switchCooldownSec": 1.5
  }
}
```

`targeting` は動的索敵を使う Enemy と共通。LowestHp は残り HP の絶対値を比較する。
