# KitCharacter でゲームとCharacter Designerのキャラクター定義を共有する

[目次](README.md) · [OniTaiji で読み込みから配置までを追う](../../examples/onitaiji-character-loading.md) ・ [Character Designerの使い方](../../toykit/designers/character.md)

キャラクター定義は `CharacterDesc`、身体の生成設定は `CharacterCreateInfo`、ゲーム内の身体は `Character` です。プレイヤー・敵・仲間・NPC は共通の CharacterRuntime で StateGraph を実行します。

作品側の定義型は `toy::kit` 直下にあります。`CharacterRole` は役割、`Collider` は身体と攻撃の当たり判定、`MotionTable` は全ロール共通の割り当てを指定します。`ResolvedMotions` は解決後のクリップ番号を保持します。読み込みと生成の関数は `toy::kit::character` にあります。

外見は `CharacterDesc::appearance`（`AppearanceDesc`）、視界は `CharacterDesc::vision`（`VisionDesc`）で指定します。[StarRelay の Toby](../../../Game/StarRelay/Scenes/RunScene.cpp) は視野角と遮蔽判定に既定値を使い、検知距離だけを変更します。

```cpp
toy::kit::CharacterDesc toby;
toby.vision = {.distance = 40, .nearDistance = 20};
```

トゥーンと輪郭線は [シーン環境のメッシュ描画設定](../../toykit/CharacterRendering.md) で指定します。

JSON でも `scale`、`yaw`、`body`、`vision`、`appearance` は全体または項目ごとに省略できます。省略時は C++ のメンバ初期値を使います。例えば上の設定に対応する JSON の抜粋は次のとおりです。

```json
{
  "vision": {"distance": 40, "nearDistance": 20}
}
```

Designer で保存すると、この 5 項目は 0 や false も含めてすべて書き出されます。モデルの倍率は 1（0.1〜6）、向きは 180 度（−180〜180）が既定です。`body.offset` は原点、`body.scale` は各軸 1 です。配列を指定するときは XYZ の 3 要素が必要です。被弾部位は `hurtboxes`、攻撃部位は `combat.hitboxes`、クリップごとの有効区間は `combat.windows` で指定します。[部位の編集方法](../../toykit/character-workflow.md)も参照してください。

キャラクター直下の `invulnerableDuringAttack` を `true` にすると、攻撃モーション中と攻撃判定の有効中は被弾を無効にします。既定値は `false` です。CharacterDesigner の外観パネルで無敵の有無と `appearance.invulnerableGlowColor` を設定できます。

作品独自の整数は `CharacterDesc::parameters` に指定します。例えば `toby.parameters = {{"strength", 12}};` に対応する JSON は直下の `"parameters": {"strength": 12}` です。空なら省略します。生成した各個体が初期値のコピーを持ち、C++ では `body.GetInt("strength")` と `body.SetInt("strength", 15)`、Lua では `ctx:getInt("strength")` と `ctx:setInt("strength", 15)` で同じ値を扱えます。未設定なら C++ では `std::nullopt`、Lua では `nil` です。ステートが変わっても個体の値は残ります。

個体の保持値と命中時の通知には同じ `toy::IntParameters` を使います。近接は `desc.combat->hitParameters`、飛び道具は `ProjectileCreateInfo::hitParameters` で指定し、直接通知は `body.ReceiveHit({{"damage", 10}, {"fire", 2}})` で送れます。どの経路でも一度に全キーを渡します。命中情報は個体の保持値に自動で書き込まれません。

JSON の `combat` では `attack`、`knockback`、`hitParameters` を個別に省略できます。`attack` を書く場合は `offset` と `scale`、`knockback` を書く場合は `enabled`、`distance`、`duration` をまとめて指定します。保存時は攻撃判定とノックバックの値を書き出します。空の `parameters` と `combat.hitParameters` は保存時に省略されます。`hp` や `damage` をキャラクター直下や `combat` 直下に書くと読み込みエラーになります。

```cpp
body.SetHitReceiver([](toy::kit::Character& target, const toy::IntParameters& hit) {
    const auto status = target.GetStatus();
    const int amount = hit.GetInt("damage").value_or(0);
    if (status && amount > 0) target.SetInt("hp", std::max(0, status->hp - amount));
});
```

`CharacterRegistry::status` に作品の `CharacterStatusRules` を登録します。生成時に `initialize` が個体を初期化し、`read` が個体値から現在 HP、最大 HP、撃破、退場方針を返します。`CharacterRuntime` は本編と Designer の登録を自動で適用します。直接作った身体には `body.BindStatus(registry.status)` で適用できます。`body.GetStatus()` が `std::nullopt` なら HP なし、未撃破です。

`OnAttackReceived` は HP の有無を問わず通知されます。受信処理が未登録なら HP は変わりません。Kit は受信処理の前後を比較し、HP が減ったときに `OnDamaged` を通知します。個体値の直接編集は命中通知を発生させません。

[標準の HP 処理](../../../ToyKit/include/KitCharacter/Combat/Health.h) は正の `maxHp` から `hp` を初期化します。正の `damage` から `defense` を引き、最低 1 のダメージを適用します。`despawnOnDeath` は 0 で残留、1 で退場です。

`toy::kit::health::SetMinimumHP(body, minimum)` は標準の被ダメージ処理の下限を設定します。現在 HP より高い下限でも回復は発生しません。0 以下で解除します。直接の HP 代入や独自の被弾処理には適用されません。

ゲーム中は `CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(*app.GetAssetManager()), data)` で登録済みの行動と標準プリセットを取得します。定義ルートを設定しない作品では、C++ で登録したキャラクターと標準プリセットを使います。`game_entry::ProjectData::Mount` を指定した作品では、さらに KitGear のキャラクター定義、Lua 宣言、状態グラフ、行動の差分を利用できます。Designer は `CharacterResolver::ForProject(paths, data)` に作品の `DefinitionPaths` を渡し、編集用に生成した API も照合します。

| 決める内容 | 場所 |
|---|---|
| モデル、大きさ、向き、見た目、コライダー、モーション、個体値、命中パラメーター、視界、役割、グラフ ID と調整値 | `CharacterDesc`（C++ で直接定義、または Character Designer で JSON を編集） |
| 生成関数の選択、配置、標準設定の上書き、独自の行動 | ゲームのコード |
| 身体と行動を組み合わせて個体を生成する処理 | ToyKit の `SpawnLayoutPlayer` / `MakeEnemyFactory` / `MakeNPCFactory` |
| 配置する種類、座標、敵の再出現までの時間 | `SceneLayoutDesc`（C++ で直接定義、または Scene Viewer で JSON を編集） |

| 役割 | 参照先 |
|---|---|
| 作品定義と生成設定 | [CharacterDesc.h](../../../ToyKit/include/KitCharacter/Definition/CharacterDesc.h)、[CharacterCreateInfo.h](../../../ToyKit/include/KitCharacter/CharacterCreateInfo.h) |
| JSON 入出力 | [CharacterFile.h](../../../ToyKit/include/KitCharacter/Definition/CharacterFile.h) |
| JSON の検証、保存、バックアップ | [CharacterFile.cpp](../../../ToyKit/src/KitCharacter/Definition/CharacterFile.cpp) |
| ゲーム固有の行動や技の登録 | [CharacterModule.h](../../../ToyKit/include/KitCharacter/Module/CharacterModule.h)、[CharacterRegistry.h](../../../ToyKit/include/KitCharacter/Module/CharacterRegistry.h) |
| 定義の参照解決と個体の生成準備 | [CharacterResolver.h](../../../ToyKit/include/KitCharacter/Asset/CharacterResolver.h)、[CharacterAsset.h](../../../ToyKit/include/KitCharacter/Asset/CharacterAsset.h) |
| 定義の読み込み、敵・NPCの生成 | [CharacterFactory.cpp](../../../ToyKit/src/KitCharacter/CharacterFactory.cpp) |
| プレイヤーの入力処理 | [PlayerControls.h](../../../ToyKit/include/KitCharacter/Control/PlayerControls.h) |
| 戦闘処理とロックオン | [CharacterCombat.h](../../../ToyKit/include/KitCharacter/Combat/CharacterCombat.h)、[LockOnController.h](../../../ToyKit/include/KitCharacter/Combat/LockOnController.h) |
| 行動パラメーターとモーションの対応 | [BehaviorData.h](../../../ToyKit/include/KitCharacter/Behavior/BehaviorData.h)、[MotionTable.h](../../../ToyKit/include/KitCharacter/Motion/MotionTable.h) |
| 標準 Action の登録 | [RegisterActions.cpp](../../../ToyKit/src/KitCharacter/Actions/RegisterActions.cpp) |
| メニューからの使用判定と即時発動 | [SkillUse.h](../../../ToyKit/include/KitCharacter/Skills/SkillUse.h)・[魔法の定義と使用](../../toykit/magic.md) |
| アイテムと魔法の共通効果 | [GameplayEffect.h](../../../ToyKit/include/KitGameplay/GameplayEffect.h) |
| キャラクター別の技とリソース | [PlayerSkills.h](../../../ToyKit/include/KitCharacter/Skills/PlayerSkills.h) |
| 敵と仲間の初期姿勢、被弾・死亡 | [EnemyRuntime.cpp](../../../ToyKit/src/KitCharacter/Behavior/EnemyRuntime.cpp) |
| 状態ごとの Behavior と Action の実行 | [CharacterRuntime.cpp](../../../ToyKit/src/KitCharacter/CharacterRuntime.cpp) |

近接攻撃の開始音と命中音を個体ごとに選ぶ場合は、`ResidentActions<PlayerSkills<>>::OnBind` で `state->SetMeleeSoundSelector(selector)` を設定します。関数は技の `SkillSound` を受け取り、再生する `SkillSound` を返します。空の関数を渡すと定義どおりの再生に戻ります。魔法や飛翔体には適用しません。

### Action の実装を探す

標準 ID の `ToyKit.` を外し、末尾に `Action.cpp` を付けると [KitCharacter/Actions](../../../ToyKit/src/KitCharacter/Actions) のファイル名になります。例えば `ToyKit.Jump` は [JumpAction.cpp](../../../ToyKit/src/KitCharacter/Actions/Movement/JumpAction.cpp) です。プレイヤーと敵の近接攻撃は [MeleeAction.cpp](../../../ToyKit/src/KitCharacter/Actions/Combat/MeleeAction.cpp) を共有します。

Gear で追加した技は `actionDefinitions` の `preset` を確認します。弾の型を差し替えられるテンプレート実装は [FireProjectileAction.h](../../../ToyKit/include/KitCharacter/Actions/Combat/FireProjectileAction.h) と [HealAction.h](../../../ToyKit/include/KitCharacter/Actions/Combat/HealAction.h) にあります。[桃太郎の操作と実装の対応表](../../examples/onitaiji-player.md#入力から-action-を選ぶ) も参照してください。

## 1. ゲームとCharacter Designerの関係

[BehaviorJson.h](../../../ToyKit/include/KitCharacter/Behavior/BehaviorJson.h) の `ParseBehaviorDeclaration`、`LoadBehaviorDeclaration`、`BehaviorDeclarationJson`、`UpdateBehaviorActions` が行動宣言の JSON を扱います。`CharacterAPIJson` と `BehaviorLuaAnnotations` は登録情報から開発用の一覧を生成します。CharacterAPI ツールは出力先の親にある `Settings.json` のキャラクター保存先を使って、個体別の技も補完候補に含めます。

CharacterDesigner は [BehaviorProject](../../../ToyKit/include/KitCharacter/Behavior/BehaviorProject.h) を通じて行動定義を扱います。`Scan` でグラフを列挙し、`Effective` で個体の差分を適用します。`Save` は Lua と宣言を先に保存し、参照の検証後にグラフとキャラクターを保存します。失敗時は変更を逆順に復元します。保存中に外部で変更されたファイルは残し、復元できなかったパスを報告します。

Character Designer で保存する v17 の JSON では、外部の行動定義を使う場合に `stateGraph` を指定する。Behavior Designer で編集したグラフは `KitGear/StateGraphs/<ID>.json` に保存される。

`appearance.lights` は `CharacterLightDesc` の配列。各要素は取り付け先の `bone` と `LocalLightDesc` 型の `light` を持つ。位置とスポットライトの照射先は指定ボーンのローカル座標で、空文字なら Actor のローカル座標で指定する。指定ボーンが見つからない場合は消灯する。

名札の文字列は `name`、高さは `appearance.nameHeight` で指定する。[HUD](../../toykit/ActorHUD.md) が見た目と表示距離を管理する。ロックオン候補と確定時の画像、地面追従は [HUD の足元マーカー](../../toykit/LockOnMarkers.md) に指定する。次の表示設定もファイルに保存する。

| 項目 | 値 | 初期値 |
|---|---|---|
| `nameHeight` | ワールド Y 方向のオフセット（−5〜30） | 4 |
| `invulnerableGlowColor` | 攻撃中の無敵時に加算する RGB。各成分は 0〜1。黒で発光を無効化 | `[0, 0, 0]` |

`vision` はプレイヤーのロックオンと敵・NPC の索敵に共通の設定。視野角 `fov` と最大距離 `distance` に加え、`nearDistance`（全方向の検知半径、0〜50）と `requireLOS`（壁や地面による遮蔽判定）を指定できる。`CharacterDesc` と `CharacterCreateInfo` の既定値は視野角 60 度、最大距離 15、全方向検知半径 4、遮蔽判定なし。検知対象のマスクはゲーム側で決める。

<a id="from-json"></a>
## 2. JSON から敵・NPC を組み立てて配置する

OniTaiji のCactoroを例に、**定義を読む → 行動を決める → 身体と行動を組み立てる → シーンに配置する** という順で見ていく。実行時はシーンが先に生成関数を登録し、配置や再出現が必要になった時点でその関数を呼ぶ。

### ① キャラクターの定義を読む

Character Designer で Cactoro を選んで **Save** を押すと、[Cactoro.json](../../../Game/OniTaiji/KitGear/Characters/Cactoro.json) に保存される。シーン初期化時に、`Definitions/` で始まるパスを指定する。

```cpp
const auto& assets = *app->GetAssetManager();
const auto c = toy::kit::character::ReadCharacterAsset(
    toy::kit::DefinitionPaths(assets), toy::kit::DefinitionPaths::Character("Cactoro"));
```

戻り値は `CharacterDesc`。この時点ではまだ個体は生成されていない。

| 読み込んだ値 | 用途 |
|---|---|
| `c.id`、`c.name`、`c.model`、`c.appearance` | 識別、表示名、モデル、名札の高さや無敵時の発光色 |
| `c.body` | 体の当たり判定 |
| `c.vision.fov`、`c.vision.distance`、`c.vision.nearDistance`、`c.vision.requireLOS` | 視野角、索敵距離、全方向検知、遮蔽判定 |
| `c.motions` | [MotionTable](../../../ToyKit/include/KitCharacter/Motion/MotionTable.h) で指定する共通の動作クリップ |
| `c.player` | [PlayerControlDesc](../../../ToyKit/include/KitCharacter/Control/PlayerControlDesc.h) で指定する操作専用のクリップ、ロックオン、カメラの壁判定 |
| `c.parameters`、`c.combat->hitParameters`、`c.combat->attack` | 個体値、命中パラメーター、攻撃判定 |
| `c.stateGraph` | 状態グラフの参照先。C++ 側で行動を定義する個体では省略できる。

ファイル名と ID の不一致やモデルの欠落は読み込み時に例外になる。生成時にはモデルの取得とクリップ番号を確認し、失敗した場合はログを出して `nullptr` を返す。

### ② 行動を決める

```cpp
auto resolver = toy::kit::runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), c);
auto resolved = toy::kit::runtime::ResolveCharacterTemplate(std::move(resolver), c);
```

[Cactoro の StateGraph](../../../Game/OniTaiji/KitGear/StateGraphs/Cactoro.json) が初期状態と遷移を定め、各状態の Behavior が登録済みの Action を要求する。NPC は `MakeNPCFactory(std::move(resolved))` を使う。C++ で独自の行動を追加するときは、ゲームで実装を登録し、Behavior Designer でその ID を選択する。

### ③ 身体と行動を組み立てる

`CharacterRuntime` が身体と状態グラフを個体ごとに管理する。生成関数にはアプリケーション `app`、出現位置 `pos`、追跡や逃走の対象 `target` を渡す。OniTaiji ではプレイヤーの身体が `target` になる。

### ④ 生成関数を登録する

シーン初期化時に解決済みのテンプレートを渡す。個体ごとに `CharacterTemplate::Instantiate()` が独立した Behavior と Lua VM を用意する。再出現時も同じ生成関数を使う。

複数のキャラクターをまとめて解決するときは、同じ `std::shared_ptr<toy::kit::runtime::CharacterDefinitions>` を `CharacterResolver::ForRuntime` または `ForProject` の第 3 引数に渡す。`ResolveScript(spec)` が返す `ResolvedBehaviorScript::source` は読み取り専用の共有文字列。ファイルの修正後に読み直すには、新しいキャッシュで解決するか `CharacterDefinitions::Clear()` を呼ぶ。既存のテンプレートと個体は解決時の本文を保持する。

```cpp
auto create = toy::kit::character::MakeEnemyFactory(std::move(resolved));
RegisterEnemy(c.id, std::move(create));
```

[敵の例](../../examples/character-factories/FieldEnemies.cpp) と [NPC の例](../../examples/character-factories/FieldNPCs.cpp) は登録時に定義を解決する。敵は既定で渡された対象を追跡する。プレイヤー陣営から対象を選び直す場合は第2引数に `EnemyTargeting::PlayerTeam` を指定する。

#### ゲーム固有の AI を渡す

ゲーム固有の状態や行動は [Cactoro の実装](../../../Game/OniTaiji/KitGear/StateGraphs/Cactoro.json) を参考に登録する。Designer で公開された行動を選び、実際のキャラクターで確認する。

固定の追跡先は `CharacterRuntime::SetTarget` で指定する。被弾で反撃させる場合は StateGraph に `ToyKit.Attacked` から Battle への遷移を設定する。[標準プリセットと移動 Action](03-kit-behavior.md) を参照。

### ⑤ シーンに配置する

定義ルートをマウントした作品では [IScene](../../../ToyKit/src/KitScene/SceneCharacters.cpp) が シーン初期化時に [ScanCharacters](../../../ToyKit/include/KitCharacter/Definition/CharacterCatalog.h) を実行し、KitGear/Characters の定義を Role 別に登録する。Player は `Players()` の選択候補になり、None は対象外。独自の処理は `DefineWorld()` で同じ ID に手動登録する。**Refresh Assets** は自動登録の候補だけを更新する。

[Field/Layout.json](../../../Game/OniTaiji/KitGear/Scenes/Field/Layout.json) の `spawners` には Cactoro、`npcs` には Noriko、`companions` には Ninja がある。[FieldScene](../../../Game/OniTaiji/src/Field/FieldScene.cpp) がプレイヤーを生成し、`SetPlayer` で Agent を渡す。

例えばCactoroをもう1体出すなら、シーン側に出現地点を追加する。すべてのCactoroの索敵距離を調整するなら、Character Designer で `Cactoro.json` を編集する。新しい種類を追加する手順は [OniTaiji の実践ガイド](../../examples/onitaiji-npc.md) を参照。

### 配置済み NPC に処理を追加する

`CharacterDesc::interaction` は任意の [InteractionSpec](../../../ToyKit/include/KitGameplay/Interaction/InteractionSpec.h)。`InteractionSpec::Create(InteractionKind::Talk, "話しかける")` で初期状態が無効の会話設定を作る。NPC の案内文、距離、接地条件、基本の有効状態、操作成立時の Signal を保持する。台本と役名は [Scene Slot](07-kit-scenario.md#配置したnpcに話しかける) に設定する。保存と再読み込みは Character の API を使う。

`DefineWorld()` または `SpawnCharacters()` で `OnNPCSpawned("Master", [this](toy::kit::Prefab& body) { /* ... */ });` を登録する。自動登録または NPCFactory が返した個体ごとに位置、向き、倍率を適用してから呼ばれる。型ごとに最後の登録が有効。配置をすべて自前で処理する PlacementFactory には適用されない。

標準 HUD の `InteractionHint` は `InteractionList::Hint` で案内した操作を記録する。次の入力で最寄りの対象が変わっていれば、その入力で別の操作を実行しない。

独自操作は `RegisterNPCInteraction` で型ごとに登録し、定義の操作より優先する。`OnNPCSpawned` と併用できる。[Star Relay](../../../Game/StarRelay/Scenes/RelayScene.h) は `RegisterNPCInteraction` で星の受け渡しを登録する。

### Player を生成する

シーンでは `SpawnLayoutPlayer("Toby")` が定義の選択から所有までを行う。[Studio からの切り替え手順](../../toykit/character-workflow.md) を参照。

[Designer のプレビュー](../../toykit/designers/character.md) では Kit 標準の Action を試せる。ゲーム固有の C++ 実装は本編で確認する。

## 3. C++ でキャラクターの設定を変更する

NPC、Enemy、Companion には生成時に `toy::AgentMoveComponent` が取り付けられます。`CharacterDesc::UsesAgentMovement()` で対象の Role を確認できます。Behavior が行動を選び、移動系 Action がコンポーネントに移動と旋回を指示します。

```cpp
desc.role = toy::kit::CharacterRole::NPC;
desc.turnSpeedDegPerSec = 360.f;
```

対応するキャラクター JSON v17 の抜粋です。

```json
{
  "role": "NPC",
  "turnSpeedDegPerSec": 360.0
}
```

`turnSpeedDegPerSec` は NPC、Enemy、Companion の JSON で必須です。Player と None には指定できません。単位は度／秒で、非負の有限値を指定します。C++ での初期値は 720、0 は即時旋回です。`ToyKit.FaceTarget` は一度の要求で目標の向きまで旋回します。移動速度は引き続き Action が決めます。

生成用の `CharacterCreateInfo::control` は表示用の None、操作用の Player、自律行動用の Agent のいずれかです。プレイヤーの操作とカメラは `MakePlayerCreateInfo` で有効にします。

C++ では `Character::GetAgentMove()` でコンポーネントを取得できます。Player と None では `nullptr` です。独自の Action から設定速度で旋回する場合は `move->TurnTo(rotation, body.GetTurnSpeedDegPerSec())` を使います。`Move(velocity, dt)` はワールド座標の速度をその場で一度だけ適用します。壁判定付きの歩行には `Character::WalkToward` を使います。

`CharacterDesc::player` は Player だけが指定できる `std::optional<PlayerControlDesc>` です。省略してもプレイヤーの移動とカメラ操作は有効です。`ResolvePlayer()` は未指定なら標準設定を返し、定義を変更しません。周回カメラの壁判定はオン、追従カメラはオフです。

ロックオンの実効値は `ResolveLockOn()` で取得します。`player`、`player.lockOn`、`player.lockOn.enabled` のどれを省略しても近接攻撃ありでオン、なしでオフになります。明示した真偽値は近接攻撃の有無を変更しても維持されます。解除距離は 35（1〜100）、見失い猶予は 0.7 秒（0〜5 秒）が既定です。

次の C++ と JSON は、ロックオンの有効化を既定に任せて解除距離だけを変更します。

```cpp
desc.role = toy::kit::CharacterRole::Player;
desc.player.emplace().breakDistance = 25.f;
```

```json
{"role": "Player", "player": {"lockOn": {"breakDistance": 25}}}
```

### 共通モーションテーブル

`desc.motions` の標準項目は `std::optional<int>` です。0 は有効で、未指定の項目は保存しません。ロールを変更しても明示値は保持されます。モデルの範囲は未使用の明示値も検査します。

`desc.ResolveMotions()` は全ロールで同じ規則を使い、解決できない任意項目に -1 を返します。`toy::kit::character::ResolveMotionClips(desc)` は解決できた標準キーと `motions.custom` を名前で参照するための表です。標準名は独自キーに使えません。

| キー | 未指定時 |
|---|---|
| battleIdle、jump、alert、observe | idle |
| combatObserve | battleIdle |
| wander、returnHome | walk |
| flee、chase、retreat、strafe | run |
| lockOnMove | strafe |
| idle、walk、run、attack、hitReact、death、cast、shoot、projectileAttack、takeOff、glide、hover、land | 代替なし |

`CharacterDesc::RequiresMotion` がロールや戦闘・飛行設定に必要な項目を判定します。全ロールで idle と flee の解決が必要です。例えば Player は `"motions": {"idle": 16, "battleIdle": 17, "run": 11, "jump": 4}` で flee に 11 を使えます。

近接技の既定値は attack です。詠唱と発射は `actionDefinitions` の `settings.motion` に `"cast"` や `"shoot"` などのキー名を指定します。独自名も使えます。参照先がない技は保存できません。

`PlayPlayerMovement` と `StandardPlayerInput` には `desc.ResolveMotions()` と独自技のコールバックを渡します。地上で停止中はロックオン時に `battleIdle`、解除時に `idle` を再生します。近接攻撃と詠唱は発動時の対象選択後に復帰先を決めます。会話中はロックオン状態にかかわらず `idle` を使います。

### モーションの再生倍率と遷移

「アニメーション」タブの割り当て表で、標準モーションと独自モーションの再生倍率を設定します。`CharacterDesc::motionSpeeds` はモーション名から正の有限な倍率への対応表です。未指定は 1 倍です。`character::ResolveMotionSpeeds(desc)` がクリップ番号に変換し、`AnimationPlayer::SetClipSpeeds` が通常再生、単発再生、自動復帰に適用します。遷移元に関係なく同じクリップは同じ倍率で再生され、別名での重複指定は保存できません。

編集には `toy::kit::character` の次の API を使います。

| API | 動作 |
|---|---|
| `GetMotionSpeed(desc, key)` | 同じクリップに解決されるキーの共有倍率を返します。未割り当てや未設定は 1 倍です。 |
| `SetMotionSpeed(desc, key, speed)` | 共有倍率を更新し、1 倍に戻すと設定を削除します。未割り当て、非有限値、0 以下の倍率は拒否します。 |
| `SetMotionClip(desc, key, clip)` | 標準・独自キーにクリップを割り当てます。`std::nullopt` は標準キーを既定に戻し、独自キーは削除します。 |
| `ResetMotionAssignments(desc, defaults)` | 割り当て、倍率、遷移を指定した定義から復元します。 |

倍率は最初に設定したキーに保存します。保存先のキーを別のクリップに変更すると倍率も移ります。変更先にすでに倍率がある場合は変更先を優先します。代替先を含めてクリップがなくなったキーの倍率は削除します。

全ロールで Character Designer の「アニメーション」→「モーション遷移」から追加・編集・削除できます。「遷移をプレビュー」は遷移元の先頭から遷移先に切り替えます。プレビュー全体の再生倍率は保存されません。

```json
"motionSpeeds": { "idle": 0.8, "run": 1.1 },
"motionTransitions": [
  { "from": "idle", "to": "battleIdle", "blendSec": 0.45 },
  { "from": "battleIdle", "to": "idle", "blendSec": 0.65 }
]
```

`CharacterDesc::motionTransitions` の各 `MotionTransitionDesc` は標準キーまたは独自キーを使います。`character::ResolveMotionTransitions(desc)` がクリップ番号の組に変換します。同じクリップへの遷移、未解決の名前、別名を含む同じ向きの重複は保存できません。逆方向は独立した設定です。

`blendSec` は 0 以上の秒数で、0 は即時切り替えです。ブレンド中は遷移元と遷移先がそれぞれの倍率で進みます。`AnimationPlayer::SetTransitions` で登録した組は単発再生とその自動復帰にも適用され、呼び出し側のブレンド秒数より優先されます。未登録の組は呼び出し側のブレンド秒数を使います。`SetSpeed` による全体倍率は乗算され、ブレンド時間は変わりません。

`CharacterDesc::combat` は `std::optional<CombatDesc>` です。未指定なら攻撃判定を生成しません。`desc.combat.emplace();` と JSON の `"combat": {}` はどちらも標準の攻撃判定、ノックバック（距離 1.2、時間 0.15 秒）、空の命中パラメーターを使います。HP の有無は作品の状態参照で決まります。

`toy::kit::CombatRequirementFor(role)` は Kit と Character Designer が共有する制約を返します。

| Role | CombatRequirement | C++ での指定 |
|---|---|---|
| None | Forbidden | 未指定。編集・保存用で、CharacterRuntime は生成できません |
| NPC | Forbidden | 未指定 |
| Player | Optional | 戦闘の有無を選べます |
| Enemy、Companion | Required | `desc.combat.emplace();` などで指定 |

定義の役割と戦闘設定が矛盾すると、読み書き、生成設定への変換、行動グラフの検証でエラーになります。演出で `MakeNPCCreateInfo()` を使う場合は、元の役割で定義を検証してから非戦闘の身体を作ります。

JSON では `combat` オブジェクトの有無が有効・無効を表します。個体値の `parameters` は戦闘設定と独立して保存されます。

生成前に `CharacterDesc` をコピーし、個体ごとの値を変えられる。行動定義は参照先のグラフを使用する。

```cpp
auto guard = c;
guard.parameters.SetInt("maxHp", 120);
auto setup = toy::kit::runtime::CharacterResolver::ForRuntime(toy::kit::DefinitionPaths(assets), guard);
return toy::kit::character::MakeEnemyFactory(ResolveCharacterTemplate(std::move(setup), guard));
```

## 4. 別のゲームをCharacter Designerで編集する

`Game/<ゲーム名>/KitGear/` を作成する。Designer でゲームを選ぶと不足している標準フォルダが作成される。一覧には `KitGear/Characters/` 以下の `.json` をパス順に表示する。モデルは **New** または **Open Model...** から選び、同じモデルを複数の ID で利用できる。保存先は `KitGear/Characters/<ID>.json`。操作は [Character Designer の使い方](../../toykit/designers/character.md) を参照。

ゲームごとの設定ファイルは不要。表示名はゲームのフォルダ名から決まり、AI テストの相手は **テスト相手** で選ぶ。見た目やモーションを引き継ぐ場合は、既存のキャラクターを **Save As** で複製する。

## Companion の生成と索敵

`auto create = MakeCompanionFactory(std::move(resolved));` で生成関数を作り、`create(app, position, leader)` にリーダーの Prefab 参照を渡す。リーダーと戦闘対象は別々の TargetHandle で保持する。

[Ninja.json](../../../Game/OniTaiji/KitGear/Characters/Ninja.json) の身体・戦闘設定と [Ninja のグラフ](../../../Game/OniTaiji/KitGear/StateGraphs/Ninja.json) の追従・戦闘・帰還を合わせて参照する。

`targeting` は動的索敵を使う Enemy と共通。LowestHp は残り HP の絶対値を比較する。

## 地上回避

[回避の設定と終了理由](../../toykit/dodge.md) を参照してください。C++ では `toy::kit::DodgeDesc` を CharacterDesc の明示設定に使用します。BehaviorContext::Request の末尾に `toy::kit::runtime::DodgeRequest{x, z}` を渡します。省略時とゼロ方向は拒否されます。

```lua
local result, handle = ctx:request("ToyKit.Dodge", {x=1, z=0})
```

`Character::IsDodging()` は移動中と硬直中に true になります。実行中の ActionInstance を [InspectDodge](../../../ToyKit/include/KitCharacter/Actions/Combat/DodgeAction.h) に渡すと、開始位置・予定終点・硬直中か・無敵区間内かを取得できます。回避以外には空の optional を返します。

## 指定位置への地上移動

Player・NPC・Enemy・Companion で [ToyKit.MoveTo](../../../ToyKit/src/KitCharacter/Actions/Movement/MoveToAction.cpp) を使えます。Behavior の requiredActions に要求 ID を加え、接地後に一度だけ要求します。配置直後で接地前の場合は Rejected になるため、接地後に移動ステートに入るか、再試行する条件を Behavior に設けてください。

```lua
local result, handle = ctx:request("ToyKit.MoveTo", {x=2, z=0, speed=2, stopDistance=0.2, timeout=10})
```

C++ では `toy::kit::runtime::MoveToRequest` を `BehaviorContext::Request` の末尾に渡します。座標はワールド XZ で、移動中の追跡や迂回はしません。[引数・結果一覧](../../toykit/move-to.md) を参照してください。独自の継続 Action も `ActionInstance::EndReason()` から終了理由の文字列を返せます。通常の Completed と Failed で履歴にコピーされ、省略時は従来のステータス名が残ります。

## 敵・仲間の突進と投射物攻撃

[CharacterDesc](../../../ToyKit/include/KitCharacter/Definition/CharacterDesc.h) に対応する設定を持つ Enemy・Companion でだけ使用できます。Character Designer の **Attributes → Combat actions** で有効にして、投射物を使う場合は ID を選び、PlayMotion で `projectileAttack` のクリップを設定します。Behavior の `requiredActions` に ID を追加し、`ctx:request` で開始したハンドルを追跡します。両方とも Movement と UpperBody を使い、被弾時に中断します。

- [ToyKit.Rush](../../../ToyKit/src/KitCharacter/Actions/Movement/RushAction.cpp) は `rush` と近接判定を使います。`speed` は毎秒の移動量、`duration` は制限秒数、`stopDistance` は停止距離です。`minDistance` と `maxDistance` で開始距離を指定し、上限 0 は無制限です。`requireClearPath` は開始時の遮蔽確認、`tracking` は追尾を有効にします。直進時は壁で停止します。最初の命中で判定を閉じ、`knockback` を適用します。`cooldownSec` は突進開始から計ります。[敵の犬丸](../../../Game/OniTaiji/KitGear/Characters/Inumaru.json) と [仲間の犬丸](../../../Game/OniTaiji/KitGear/Characters/InumaruCompanion.json) で設定を比較できます。
- [ToyKit.ProjectileAttack](../../../ToyKit/src/KitCharacter/Actions/Combat/ProjectileAttackAction.cpp) は `projectileAttack.projectile` で指定した投射物を、`motions.projectileAttack` の再生に合わせて発射します。`firstShot` と `interval` はモーション全体を 1 とした初弾時刻と間隔です。`count` は 1〜256 で、最終弾が 1 未満に収まるようにします。`height` は発射位置の高さ、`minDistance` は初弾前の接近中断距離です。`lockDirection` が有効なら初弾の方向を保持し、無効なら毎回狙い直します。各弾の発射前に射線を確認します。`airborne` が有効なら `flight` と目標高度への到達が必要です。`duration` は動作時間の目安です。終了・中断後の `cooldownSec` を省略すると State の `attackCooldownSec` を使います。[敵の翡翠](../../../Game/OniTaiji/KitGear/Characters/Hisui.json) と [仲間の翡翠](../../../Game/OniTaiji/KitGear/Characters/HisuiCompanion.json) が使用例です。

両方の `sound` は任意で、マウント名を含む `path` と `volume` を指定します。[RangedAndMelee](../../../ToyKit/Assets/Behaviors/RangedAndMelee.lua) の飛行の引き継ぎや着地硬直は [AimActions](../../../ToyKit/src/KitCharacter/Actions/Targeting/AimActions.cpp) が担当します。個体のバインド時に `CharacterRegistry::projectileCooldown` で再使用待ちを共有し、`onProjectileAttackStarted` で攻撃開始を受け取れます。

### 射撃準備と追従からの引き継ぎ

`ctx:trait("airborneAttack")` は投射物攻撃を持つ個体で、空中射撃なら 1、地上射撃なら 0 を返します。`ToyKit.BeginAim` が構えまたは離陸、`ToyKit.Aim` が向き直り、`ToyKit.EndAim` が構えの解除または降下を担当します。`ToyKit.WaitForShot` は再使用待ちや着地硬直中に対象を向きます。`ToyKit.SeekShotPath` は射線が遮られたときに横移動を始めます。RangedAndMelee は一度だけ射線を取り直します。

飛行追従中の仲間が `ToyKit.TargetSeen` で射撃に移ると、高度を維持し、戦闘飛行の 4 秒をその時点から計ります。追従へ戻っても射撃の再使用待ちは維持します。敵は着地後 1.5 秒間、攻撃を休みます。

## 敵・仲間の飛行

CharacterDesigner の Flight を有効にし、PlayMotion の takeOff、hover、glide、land を
高度変化のないクリップへ割り当てる。各クリップは通常の PlayMotion と同じ手順でプレビューできる。
`CharacterDesc::flight`（FlightDesc）の height は足裏から地表までの高さ、
riseSpeed と fallSpeed は毎秒の上昇・下降量の上限。いずれも正の有限値を指定する。

Lua で `ctx:request("ToyKit.TakeOff")` が Started を返すと上昇する。
昇降中は判断を待ち、`ctx:trait("flight")` で 0 接地、1 上昇・高度調整、2 滞空、3 降下・落下を区別する。
滞空時は ToyKit.Hover で向き直り、ToyKit.Glide（x の符号で左右）で横移動、
ToyKit.Land で降下を開始する。被弾や状態離脱時も降下し、死亡・退場時は通常重力へ戻る。
C++ の Character::Gravity() は重力なしの個体では nullptr を返す。

飛行設定付きの仲間は ToyKit.FollowLeader で飛行中に glide、地上で chase を再生する。
飛行中は斜面に沿った高低差が昇降速度を超えないように追従速度を制限する。
Lua の `ctx:trait("travelXZ")` は前回の索敵更新からの水平移動距離を返す。
壁による押し戻しも含むため、リーダーと同じ速さで進む場合とその場で止まった場合を区別できる。
飛行設定付きの仲間は空中で壁・床として扱わず、接地後は元の属性に戻す。
移動時の地形制限と壁からの押し戻し、索敵と被弾の判定は飛行中も有効。

## 接地位置に応じた足音

[FootstepSurface.h](../../../ToyKit/include/KitCharacter/FootstepSurface.h) の `FootstepSurfaceAt(areas, point, fallback)` はローカル XZ 座標を含む最初の領域の地面名を返します。`FootstepArea` の幅・奥行きは中心から端までの距離で、`ellipse` を有効にすると楕円になります。

`SelectFootstep(sounds, surface, foot, fallback)` は `FootstepSounds` の一覧から左足（0）または右足（1）の音源を選びます。該当する地面や音源が未指定なら既定音を返します。いずれの戻り値も `string_view` なので、元の文字列の寿命内で使用してください。`Character::SetFootstepContacts` のコールバックから利用できます。

### Guard

[防御の設定と判定](../../toykit/guard.md) は `toy::kit::GuardDesc` で定義します。Lua の `ctx:request("ToyKit.Guard")` は手動解除まで保持し、`ctx:request("ToyKit.Guard", {duration=0.8})` は開始から 0.8 秒で終了します。C++ では `runtime::GuardRequest::duration` に構え時間を超える秒数を指定します。

`Character::IsGuarding()` は構え始めから true です。`InspectGuard()` の ready で防御の有効化を確認できます。`OnGuarded()` は成功ごとに GuardedEvent を通知します。incoming と reduced は部位倍率適用後、通常の防御力適用前の攻撃値です。HP が減少した場合は DamageEvent の guarded でも判別できます。

### Cast

[Cast の設定と時刻](../../toykit/cast.md) は CharacterDesc の CastDesc に定義します。CastSeconds は秒数、CastMotion は攻撃モーションの進行率で制御します。標準の ToyKit.Projectile は effect 名です。実行時は独自に割り当てた ID を使います。

作品側では CharacterRegistry::castEffects に CastEffect を登録します。accepts は対象と設定の検証、warning は予告の開始・解除、fire は各波の発射を担当します。CastWave の参照は呼び出し中のみ有効です。命中時まで保持する値はコピーしてください。実行中の ActionInstance に [InspectCast](../../../ToyKit/include/KitCharacter/Actions/Combat/CastPreset.h) を使うと、照準点、進行時間、発射済みの波数を取得できます。

CastProgress::phase は Charging（詠唱）、Firing（連射中または攻撃判定中）、Recovery（硬直）を区別します。単発の直進弾は発射した更新で Recovery に移ります。CharacterRuntime::CancelAction(handle) は現ステートが所有する Action を解除します。敵の被弾中など Behavior の Tick を休止している間もプレビューから呼び出せます。Lua では従来どおり ctx:cancel(handle) を使います。

### HitWindows を使う Melee

敵・仲間の WindowMeleeDesc には説明文 description と任意の MeleeApproach を設定できます。approach を省略するとその場で攻撃します。stopDistance は停止間合いの上限、maxDistance は最大前進距離、returnRatio は実際の前進距離のうち戻る割合です。攻撃開始の判定は従来どおりステートの combat.attackRange を使います。[定義例と検証条件](../../toykit/melee-extension.md)も参照してください。

### LeapAttack

[LeapAttack の設定例](../../toykit/leap-attack.md) を参照してください。LeapAttackDesc は startRange と MeleeApproach を必須とし、Enemy と Companion の既存の攻撃判定区間を使います。実行時はキャラクターに割り当てた ID を要求します。

作品モジュールは CharacterRegistry::onLeapWarning に、要求 ID、TargetHandle、開始時 true・解除時 false を受け取る処理を登録できます。対象の消失後は Resolve() が null になるため、通知時に確認します。終了処理からも呼ばれるため例外を投げないようにします。InspectLeap は開始位置と壁による短縮前の予定位置を返します。Character::AttackApproachOffset() は実行中の踏み込みの変位を返し、壁やノックバックによって変わる場合があります。
