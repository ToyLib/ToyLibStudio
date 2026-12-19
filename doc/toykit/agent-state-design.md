# Phase 8　Agent の状態と Behavior を Character Designer で組み立てる

調査基準は `372dc067`。Phase 8.7 まで実装済み。[Character Designer の操作](designers/character.md) と [OniTaiji の Player](../examples/onitaiji-player.md) を参照。

## ゴール

キャラクター作者は状態に名前を付け、各状態に登録済みの C++ Behavior か Lua ファイルを 1 つ割り当てる。遷移先と条件を選び、必要ならその場で Lua を書く。Designer とゲームは同じ定義から同じ Agent を生成する。

最初に完成させる例は、普段は徘徊し、相手が近づくと Lua で振り向く NPC。次に OniTaiji の Player を Field と Battle に分ける。既存の単一行動は一切編集せずに使える。

```text
Agent<Character>
├─ Body                         位置、姿勢、当たり判定、HP
├─ AgentContext                 配置時の基準位置、対象ハンドル、共有サービス
├─ 個体に常駐するゲーム処理       MP、詠唱、Signal 接続
└─ Behavior の状態管理           KitStateMachine<StateIndex>
   ├─ Field      → C++ の移動 Behavior
   ├─ Battle     → LuaBehavior
   ├─ Dialogue   → 会話中の操作制限
   └─ Dead       → 死亡時の処理
```

**決定案**　Agent が状態と Behavior の対応を所有する。外側の状態は、その時点で誰が入力・更新を受け取るかを決める。追跡中の待機・追跡・帰還など、ひとつの行動の内部手順は既存の CompositeBehavior に任せる。Designer の初版は外側の 1 階層だけを編集する。

## Phase 8.1 の使い方

[AgentStateBuilder と AgentContext](../../ToyKit/include/KitBehavior/AgentStates.h) で全状態を組み立て、[Agent](../../ToyKit/include/KitBehavior/Agent.h) の生成時に渡す。以下では FieldBehavior と BattleBehavior はゲーム側で定義した IBehavior、target は対象の Prefab、desc は CharacterDesc とする。

```cpp
using namespace toy::kit;
AgentStateBuilder states("Field");
states.SetTarget(target.GetTargetHandle());
states.AddState("Field", std::make_unique<FieldBehavior>());
states.AddState("Battle", std::make_unique<BattleBehavior>());
states.AddTransition("Field", "Battle", [](const AgentContext& ctx) {
    return ctx.Target() != nullptr;
}, "Target acquired");
states.AddTransition("Battle", "Field", [](const AgentContext& ctx) {
    return !ctx.Target();
}, "Target lost");

auto agent = std::make_unique<Agent<Character>>(app, placement, std::move(states), desc);
```

- 生成時の `placement` は AgentPlacement。指定しないコンストラクタもある。条件は再評価されるため副作用を持たせない。対象を切り替えるときは `agent->States()->Context().SetTarget(...)` を使う。
- `OnStart(Prefab&)` は各 Behavior の初回のみ。`OnEnter(AgentContext&)` と `OnExit(AgentContext&)` は入退場ごと。Context から Body、HomePosition、Target、State、Elapsed を取得できる。状態限定の通知は OnEnter 内の `ctx.Listen(signal, handler)` で購読し、退場時に自動解除する。従来の Connect は永続購読のまま。
- `States()` から Current、Pending、Elapsed、History を参照できる。履歴は直近 64 件。状態切替後は GetBehavior を取り直す。従来の単一 Behavior は Default と表示し、内部 FSM を確保しない。独自の IAgent 実装で States が未対応なら nullptr を返す。
- 遷移の優先順は AddRequiredTransition → ForceState → AddGlobalTransition → RequestState → AddTransition。条件は各群の登録順、明示要求は同種の最後の有効な要求を採用する。必須条件は直前に判定するため Pending の表示に含めない。採用されなかった要求は持ち越さない。通常条件の予約が失効したら、その更新後に再判定する。
- シーン管理外で生成した Agent は、Body や参照先が有効なうちに `agent->Stop()` を呼ぶ。停止後は更新・入力・衝突を受け付けず、再度 Stop しても再退場しない。デストラクタは購読を解放するが OnExit を実行しない。
- 実行例と境界条件は [BehaviorTests.cpp](../../tests/ToyKit/BehaviorTests.cpp) の AgentContracts、StateMachineContracts、AgentStateLifecycle、AgentStateRules を参照。

## Phase 8.2　C++ の徘徊と Lua の見守りを切り替える

[Watch.lua](../../Game/OniTaiji/Assets/Scripts/Watch.lua) は、入場回数を `self.visits` に記録する NPC のサンプル。
[GameplaySmoke.cpp](../../tests/Smoke/GameplaySmoke.cpp) の CheckLuaNPC で、OniTaiji のモデルと組み合わせている。
以下のコードでは `npc` は NPC の CharacterData、`assets` はゲームの Assets フォルダ、`target` は追跡対象の Prefab。

```cpp
using namespace toy::kit;
using namespace toy::kit::character;
AgentStateBuilder states("Roam");
states.SetTarget(target.GetTargetHandle());
states.AddState("Roam", BuildNPCBehavior(npc, Routine::Wander, nullptr));
auto watch = npc;
watch.behavior.script = "Scripts/Watch.lua";
states.AddState("Watch", BuildNPCBehavior(watch, Routine::Lua, nullptr, assets));
states.AddTransition("Roam", "Watch", [](const AgentContext& ctx) {
    return ctx.Target() && GetDistanceXZ(ctx.Body(), ctx.Target()->GetPosition()) <= 6;
}, "near");
states.AddTransition("Watch", "Roam", [](const AgentContext& ctx) {
    return !ctx.Target() || GetDistanceXZ(ctx.Body(), ctx.Target()->GetPosition()) > 8;
}, "far or lost");
Agent<Character> agent(app, AgentPlacement{Vector3::Zero}, std::move(states), MakeNPCDesc(npc));
```

- 複数状態では `states.SetTarget` のハンドルを Lua と CompositeBehavior が共有する。単一行動では従来の個別設定を使う。Lua の `onStart` からも対象を参照できる。
- 入場ごとに `onEnter(self)`、離脱と明示的な Stop で `onExit(self)` を実行する。通常の再入場では `self` を保持する。徘徊に戻ると内部の経過時間と目的地を引き継ぎ、`IAction::OnResume` で表示を復元する。
- 遷移前の `PrepareEnter` でファイルとトップレベルで読み込む依存モジュールを検査する。読み込めない場合は元の行動を継続し、`States()->TransitionError()` から理由を確認できる。初期状態には戻る先がない。初期化・入場の実行エラーは `LuaBehavior::LastError()` を確認する。
- プレビューの `ReloadNPC()` は、現在状態なら新しい環境で onStart と onEnter を呼ぶ。失敗時は直前の正常な環境を保持する。離脱中は次の入場まで実行を延期する。処理済みの外部副作用は元に戻らない。
- Designer から単独で Watch.lua を試すこともできる。状態の組み合わせと遷移条件はC++ または v10 の JSON で設定する。

## 実装調査と設計への影響

| 現在の実装 | 確認した挙動 | Phase 8 での対応 |
|---|---|---|
| [Agent.h](../../ToyKit/include/KitBehavior/Agent.h)・[IAgent.h](../../ToyKit/include/KitBehavior/IAgent.h) | Body と単一の unique_ptr を所有。構築時に衝突を接続し、アクティブなら OnStart。入力・更新・衝突も IsActive で制限。GetBehavior は空を許す | 既存コンストラクタを維持し、構築前に全状態を確定できる経路を追加。衝突接続は 1 本だけ |
| [MakeAgent.h](../../ToyKit/include/KitBehavior/MakeAgent.h)・[SceneCharacters.cpp](../../ToyKit/src/KitScene/SceneCharacters.cpp) | MakeAgent は配置を適用してから初期化。シーンの AddNPC でも配置処理がある | 遅れて入る状態が初回入場地点を帰還地点にしないよう、生成時の配置を共有する。回転・スケールも必要な経路は AgentPlacement を渡す |
| [KitStateMachine.h](../../ToyKit/include/KitCore/KitStateMachine.h) | Start で即入場。To は最後の予約を次の Update 冒頭で適用。同一状態なら再入場せず時間維持。入場時 0、初回更新時 dt。重複登録は置換され、未知の ID も拒否しない | 遷移適用・タイマーを再利用。名前解決と優先順位は外側で処理し、検証済みの遷移を 1 件だけ渡す。既存利用者の To の意味は変えない |
| [CompositeBehavior.h](../../ToyKit/include/KitBehavior/CompositeBehavior.h)・[IAction.h](../../ToyKit/include/KitBehavior/IAction.h) | IAction 更新後、登録順の最初の成立条件で予約。抽選、滞在時間、ホーム位置、Describe を持つ。OnStart で内部 FSM を開始 | Chase・Flee・Wander・戦闘の内部状態を平坦化しない。再入場ごとの OnStart 再実行は禁止。内側の再開・再初期化を明示する |
| [Routines.cpp](../../ToyKit/src/KitCharacter/Routines.cpp)・[CharacterFactory.cpp](../../ToyKit/src/KitCharacter/CharacterFactory.cpp) | Idle は空の Behavior。Lua は NPC 限定で対象・モーション・上書き値を渡す。非 Lua の初期姿勢は生成後にも設定 | 旧 Idle の nullptr と新規の明示的 Idle 状態を区別。新経路は入場直後に別のアニメーションを上書きしない |
| [IScene.cpp](../../ToyKit/src/KitScene/IScene.cpp)・[入力処理](../../ToyKit/src/KitScene/IScene_Interaction.cpp) | UI ポーズ中は通常更新を省略。会話決定時は入力を消費。Player → Scene → NPC 等の順に更新。Enemy・Companion は行動不能時などに更新自体を省略 | 入力の二重配送を防ぐ。ポーズ解除まで進まない遷移や、行動不能でも必要な死亡遷移を扱う |
| [Player.cpp](../../ToyKit/src/KitCharacter/Control/Player.cpp)・[FieldSceneBase.cpp](../../Game/OniTaiji/Scenes/FieldSceneBase.cpp)・[OnitaijiPlayer.cpp](../../Game/OniTaiji/Actors/OnitaijiPlayer.cpp) | Player は専用 factory が差し替え可能。標準は OnStart で被弾接続。OniTaiji は mControls を HUD が参照し、技・魔法・演出・Signal を同じ Behavior が管理 | 既存 PlayerControlBehavior を状態数分作ると接続や消費が重複する。個体常駐処理を先に抽出する |
| [CharacterFile.cpp](../../ToyKit/src/KitCharacter/CharacterFile.cpp)・[CharacterCpp.cpp](../../tools/Studio/CharacterDesigner/CharacterCpp.cpp) | version 9 のみ受理。routine と trigger を必ず読む。Lua パスと数値上書きは単一。Role 別制約あり | v9 無変更の経路と v10 の明示的な新形式を両方テスト。C++ コピー出力も同時対応 |
| [CharacterDesigner.cpp](../../tools/Studio/CharacterDesigner/CharacterDesigner.cpp)・[BehaviorTest.cpp](../../tools/Studio/CharacterDesigner/BehaviorTest.cpp)・[PlayerTest.cpp](../../tools/Studio/CharacterDesigner/PlayerTest.cpp) | Lua 選択・保存前チェックは NPC かつ単一 script。テストは GetBehavior の具象型を確認。PlayerTest は標準 CreatePlayer を使用 | 状態ごとの編集対象と実行中の状態を区別。ゲーム固有の生成に必要なサービスがない場合は診断を出す |

## 実行契約

### 所有とライフサイクル

- 設定データと実行インスタンスを分ける。読み込み時に文字列 ID を検証し、連続した StateIndex に変換する。構築済みの定義を Agent に渡し、Body の配置後に開始する。既存の構築中 OnStart と後付けの AddState / Start が競合しないよう、組み立ては専用ビルダーで行う。
- 単一 Behavior は論理上 Default 1 状態。単一用の軽量経路を許し、既存の空 Behavior と GetBehavior の結果を維持する。複数時の GetBehavior は現在のものだけを返す。シーンは表示用の値を取得し、HUD に渡す。
- IBehavior の既存シグネチャを保つ。既定で空の OnEnter / OnExit を追加し、共有情報は生成時に渡す。全サブクラスの引数を一斉に変更しない。状態ごと・個体ごとに独立した Behavior を所有する。同じ Lua ファイルでも self、タイマー、上書き値は独立する。
- 初回は OnStart → OnEnter → 通常処理。再入場は OnEnter のみ。離脱時は OnExit。状態の寿命は個体と同じ。初期非アクティブなら初回有効化時まで開始を待つ。非アクティブ化やポーズは停止であり、再入場ではない。
- 終了時は明示的な停止処理で最終 OnExit と購読解除を 1 回だけ行う。Body とサービスが有効なうちに各状態を破棄する。デストラクタから任意の Lua や破棄中のシーンを呼ばない。
- 初版の複合行動は内部 FSM と保留中の遷移を休止・再開する。再入場時は現在の姿勢を再適用する。毎回初期状態に戻す場合は専用のリセット処理が必要。ホーム位置は Agent の配置を使用する。
- 共有対象は TargetHandle で解決し、退場済みの相手は対象なし。入力・衝突・戦闘通知は現在状態にだけ配送する。衝突相手の一時ポインタは保存しない。Lua には安全にコピーできる項目だけを公開する。

### 遷移の順序

1. 判定に使う共有状態を更新する。通常の条件は現在 Behavior の OnUpdate 後に評価し、候補を予約する。入力・Signal・衝突からは要求だけを記録する。
2. 次の Agent 更新の先頭で候補を選ぶ。優先順は死亡等の必須遷移 → テスト時の強制指定 → 全状態共通の条件 → 明示要求 → 現在状態の条件。各群は一覧の上から最初の成立を採用する。同一状態への候補は飛ばす。必須条件は適用直前にも確認する。
3. 予約時の非必須条件は適用直前にも再確認し、対象消失等で失効したら破棄する。条件は副作用のない判定に限る。会話開始など一度だけ届くイベントは消費まで保持する。抽選は既存の内側の FSM に残す。
4. 遷移は更新 1 回につき最大 1 件。旧 OnExit → 初回だけ新 OnStart → 新 OnEnter → 新 OnUpdate(dt)。入退場中に生じた要求は次回以降。履歴には遷移元、先、理由、旧状態の経過秒を記録する。
5. 更新前の入力は、その時点の現在状態だけが受け取る。新状態には再送しない。死亡確定後や会話開始決定後は旧状態の攻撃・移動を抑止する。停止中に遷移や時計を進めない。会話で即座にポーズする場合、開始・終了通知を常駐側で記録し、解除後に終了済みの会話へ遅れて入らないようにする。

**実装上の注意**　KitStateMachine は OnExit が呼ばれた後に遷移先を確定する。未登録 ID、ファイル不足や構文不正はその前に検出する。初回 Lua 初期化・入場での実行エラーは完全な巻き戻しを仮定しない。該当状態の入力・更新を停止し、診断と再試行を提供する。既存の再読み込み失敗時には直前の正常な環境を維持する。

## HP・MP と HUD の分担

**シーンが表示に必要な値を拾う。** プレイヤーの各 Behavior はゲージを知らず、HP・MP に直接代入しない。残量による判断が必要なら読み取り専用の値を参照し、技の使用や回復を要求する。HP・MP の計算をシーンの描画処理に移す必要はない。

### Phase 8.6 の実装

[PlayerControlBehavior](../../Game/OniTaiji/Actors/OnitaijiPlayer.cpp) は初回入場で個体専用の `PlayerCombat` を起動し、`AgentContext::SetResidentUpdate` に更新を登録する。登録は Agent ごとに 1 回。現在の行動の更新後に 1 回だけ実行し、状態の退場では維持する。Agent の停止・破棄時に所有権を手放し、戦闘通知の購読も解除する。MP、詠唱、発射済みの火球、回復演出、Lua の実行環境はこの個体に属する。

[FieldSceneBase](../../Game/OniTaiji/Scenes/FieldSceneBase.cpp) は弱参照から戦闘データと対象の本体を解決し、[BindPlayerHud](../../Game/OniTaiji/UI/PlayerHud.cpp) へ表示値を返す。対象が無効なら `ShowGaugeWhen` でゲージを隠す。HUD がない場合も戦闘処理は同じように進む。


```text
Field / Battle / Lua → 技・回復の要求 → 戦闘処理が検証して反映
                                          ├─ Character の HP
                                          └─ 個体に属する MP・待ち時間
                    Scene が両方から値を読む ↑
                           ↓
                   PlayerHudValues → HudBindings
```

| 対象 | 値の所有・更新 | 読み取りと表示 |
|---|---|---|
| HP・最大 HP | 既存の Character とダメージ・回復処理。死亡通知もここから出す | Scene が GetHp / GetMaxHp を読む |
| MP・最大 MP・魔法の待ち時間 | OniTaiji の個体別戦闘データ。使用可否、消費、自然回復、詠唱取り消しを一度だけ実行 | Scene が戦闘データの読み取り口から残量と進捗を取得 |
| HUD | Scene が表示用スナップショットを作成。値の正本は複製しない | PlayerHud がゲージの割合、丸め、警告色、OK 表示を決める |

- 最初は OniTaiji 専用の型付き `PlayerHudValues{hp, maxHp, mp, maxMp, magicProgress}` で十分。汎用の文字列辞書や Lua の `parameters` に実行中の HP・MP を混ぜない。`parameters` は初期設定用。
- `FieldSceneBase::mControls` は廃止した。シーン側に現在の個体を解決する読み取り口を置き、BindPlayerHud には値の取得関数かシーン内の安定した表示用データを渡す。ゲージごとに古い個体をキャプチャしない。
- `IScene::Tick` は `mHud.UpdateValues()` の**後**に `UpdateHud()` を呼ぶ。後者で収集すると 1 フレーム遅れる。ゲーム側更新を終えてバインドを評価する時点で同一の値を読む。ポーズ中の再表示で自然回復や消費を進めない。
- 退場・再生成で参照を解消し、対象不在ならゲージを非表示にする。再生成時は新個体の値へ切り替える。MP がないゲームや HUD のない Designer でも Behavior が動作する。
- 状態をまたいで残す値とシーンをまたいでセーブする値は別の判断とする。Phase 8 は同一個体内での保持までを扱う。

### Phase 8.7 の実装

- `CharacterStateRegistry::ForGame(game, role)` で登録を分離する。NPC 用の `NPCRegistry` は互換名として維持する。同名の `ToyKit.Lua` も Player では入力用の `ReadPlayerInput` を通し、別の Role の行動・条件は解決しない。
- `CreatePlayer` は個体の初期化を初回入場前に一度だけ行う。OniTaiji 本編と PlayerTest は共に `MakePlayerControls` を使い、シーンだけが HUD 用の弱参照を受け取る。v9 の単一行動も読み込める。
- Toby の Field は C++、Battle は Lua。通常の遷移はロックオンの有無で判定する。`ToyKit.Defeated` は登録順によらず最優先で、成立中は強制切替も抑止する。`ToyKit.Dialogue` は会話の開始・終了時に入退場だけを実行し、時間を進めずに元の状態へ戻す。
- [GameplaySmoke](../../tests/Smoke/GameplaySmoke.cpp) で両カメラ、状態別入力、会話、死亡、戦闘をまたぐ MP と HUD を検査する。

## データと登録

### Phase 8.3　NPC の登録と生成

ゲームの初期化時に [NPCRegistry](../../ToyKit/include/KitCharacter/NPCRegistry.h) の `NPCRegistry::ForGame("OniTaiji")` を取得する。例えば `registry.behaviors.Add("OniTaiji.Guard", guardSpec)` で行動を、`registry.conditions.Add("OniTaiji.Alert", alertSpec)` で条件を追加する。ゲーム名は Assets の親ディレクトリ名に合わせる。独自機能を Designer でも使う場合はそちらでも登録する。

- `BehaviorSpec` には説明、数値引数の範囲と必須指定、必要なモーション、状態ごとに行動を生成する関数を渡す。標準は `ToyKit.Idle`、`ToyKit.Wander`（任意の `radius`）、`ToyKit.Flee`、`ToyKit.Chase`、`ToyKit.Lua`。
- `ConditionSpec` は数値引数から判定関数を作る。標準は `ToyKit.HasTarget`、`ToyKit.NoTarget`、下例の距離条件、入場から指定秒数以上で成立する `ToyKit.Elapsed`（`seconds`）。
- 通常の `CreateNPC` は `behavior.machine` があれば登録を解決して Agent を構築する。明示的に Routine を渡すオーバーロードは単一行動で上書きする。
- [GameplaySmoke](../../tests/Smoke/GameplaySmoke.cpp) では JSON を読み込み、下例の距離条件と対象消失による復帰を検証する。

### Character JSON

単一行動は従来の v9 を読み書きする。複数状態へ明示的に切り替えたキャラクターだけ v10 を使う。以下は v10 の `behavior` の中身のみ。既存の外見、モーション、戦闘データ等はそのまま残す。

```json
{
  "initial": "Roam",
  "states": [
    { "id": "Roam", "behavior": "ToyKit.Wander" },
    {
      "id": "Watch",
      "behavior": "ToyKit.Lua",
      "script": "Scripts/Watch.lua",
      "parameters": { "noticeDistance": 8 }
    }
  ],
  "transitions": [
    { "from": "Roam", "to": "Watch", "condition": "ToyKit.TargetWithin", "args": { "distance": 6 } },
    { "from": "Watch", "to": "Roam", "condition": "ToyKit.TargetBeyond", "args": { "distance": 8 } },
    { "from": "Watch", "to": "Roam", "condition": "ToyKit.NoTarget" }
  ]
}
```

6 以下で入り、8 を越えたら戻る。距離は XZ、対象不在なら距離条件は両方 false。異なる閾値で境界付近の往復を防ぐ。Watch.lua は既存の Look at target テンプレートから作れる。初版の Wander は既存のキャラクター設定を使用する。状態ごとに異なる値を持つ C++ Behavior には登録された引数のみを渡す。

- 保存キーは名前空間付きの固定 ID。表示名は別管理。状態名は英字から始まる英数字と _、大文字小文字を区別する。全状態共通の始点は予約名 `*`。死亡などの必須条件はゲームの登録側が指定し、任意の JSON から優先度を昇格させない。
- 読み込みを構造検査と実行環境での解決に分ける。重複 ID、初期状態の欠落、無効な参照、同一状態への明示遷移、未対応 Role、引数型・範囲、必須モーション、全 Lua パスを検査。到達不能状態や常に先行条件が勝つ行には警告する。
- 未登録のゲーム機能は ID と元の値を保持して診断し、起動を止める。勝手に Idle へ置換しない。未解決のまま破壊的に再保存しない。Lua は既存の Assets/Scripts 配下の検査を全状態に適用する。
- v9 → v10 では選択中の単一行動を Default に移す。trigger や複合パラメータを無損失で表現できない Role では変換を提供しない。逆変換は同等の単一行動だけ。旧エディタは v10 を読めないため変換前に明示する。

### 共通の登録口

| 登録先 | 定義するもの | 例 |
|---|---|---|
| BehaviorRegistry | ID、説明、Role、必要サービス・モーション、引数仕様、生成関数 | ToyKit.Idle、ToyKit.Wander、ToyKit.Lua、OniTaiji.Field |
| ConditionRegistry | ID、説明、引数仕様、読み取り専用の条件判定 | ToyKit.TargetWithin、ToyKit.NoTarget、OniTaiji.BattleStarted |
| [LuaAPIRegistry](../../ToyKit/include/KitScript/LuaAPIRegistry.h) | 状態の実行環境に公開する関数、イベント、プロパティ、列挙値、使用条件 | onEnter、onExit、self.game:fireBall |

ToyKit 標準を登録し、選択ゲームの登録分を加える。Studio はメタデータを使って選択肢を表示する。プレビューには実行可能な factory とサービスの両方が必要。未接続時は参照専用と不足理由を表示し、他ゲームの登録を混ぜない。初版の条件は登録済みの C++ 判定に限定し、任意 Lua 式の評価は後続に回す。

## Character Designer の操作

1. **Behavior** で Single / State Machine を選択。Single は今の編集画面を維持する。
2. **States** で初期状態、追加・複製・改名・削除、C++ / Lua を編集。改名時に初期状態と全遷移を一括更新する。参照中の削除は置換先を指定するか中止する。
3. 選択中の状態だけを詳細表示する。C++ は登録済み設定、Lua は Script / New / Edit / API Reference / Parameters。ファイルの保存とキャラクターの保存は独立。同じファイルを参照している他状態を明示し、上書き値は状態ごとに保持する。
4. **Transitions** で From / To / Condition / 引数を編集。並べ替えが判定順に反映される。共通条件と状態別条件の優先順位を画面で区別する。
5. **Test** で現在・直前の状態、滞在時間、予約先、遷移理由と履歴、内側の行動、Lua の self とログを表示する。強制切替も通常の遷移経路を通す。Pause / Step は外側の FSM も対象。構造変更は Restart、値やコードの変更は対象状態だけ再読み込みする。
6. Lua の初回ロード時は onStart → onEnter。再入場は onEnter のみ。既存 v9 の Lua の要件は変更しない。新形式では onEnter のみの状態も許可する。再読み込みは新環境で初期化し、現在状態なら onEnter を再適用する。遷移履歴・滞在時間は維持し、非アクティブな状態は次回入場まで再実行しない。実行済みの外部副作用は巻き戻せないため、初期化からの生成要求は成功後に確定する。

## 実装フェーズと完了条件

各段階を独立したコミット単位とし、旧形式の互換テストを継続する。

| Phase | 作業範囲 | 完了を判定するテスト |
|---|---|---|
| **8.0 現状固定** | Agent、KitStateMachine、CompositeBehavior の挙動を小さなテストで固定。対象は [BehaviorTests](../../tests/ToyKit/BehaviorTests.cpp) と単体用の記録 Behavior | 配置後の開始、非アクティブ、空 Behavior、最後の予約、同一状態、初回 dt、抽選と判定順を再現 |
| **8.1 Agent の状態管理** | ビルダー、StateIndex、AgentContext、初回開始・入退場、入力・衝突配送、遷移要求と履歴。既存の単一構築経路を維持 | C++ 2 状態を往復。初期化は各 1 回、入退場順、同時成立、再入要求、破棄時の購読解除、旧 GetBehavior を検証 |
| **8.2 C++ と Lua の混在** | LuaBehavior に入退場を追加。共有対象、状態別 self、既存の複合行動の再開を接続 | コードから Wander → Watch.lua → Wander を繰り返す。対象消失、初回入場失敗、Lua 修正、同じファイルの別個体で干渉なし |
| **8.3 登録とデータ** | Behavior / Condition 登録、v9・v10 の読み書きと検証、C++ 出力、NPC factory。構造検査とサービス解決を共有 | サンプル JSON をゲームで実行。往復保存、全既存 v9、重複・欠落・未知 ID、無効パス、別ゲームの登録混入を検査 |
| **8.4 Designer 編集** | NPC の States / Transitions、登録済み C++ 設定、状態ごとの Lua 作成・編集・パラメータを統合 | GUI だけで例を新規作成し、改名・並べ替え・保存・再起動後に同じ構成を復元。別状態の変更を消さない |
| **8.5 Designer テスト** | 現在状態、履歴、強制切替、一時停止、ステップ、再読み込み。ゲームと同じ Agent 生成経路を利用 | 距離 6 → 7 → 9 と対象消失で期待どおり遷移。構文エラー復旧、共有ファイル、ゲームとの履歴一致。**ここが NPC 版の完成点** |
| **8.6 Player の常駐処理と HUD** | OniTaiji の戦闘データ・通知を状態から独立。Scene が値を収集し mControls 依存を廃止。既存の単一 Player で先に検証 | HP・MP・待ち時間が HUD と同フレームで一致。ポーズ、死亡、再生成、HUD なし、技の二重消費・二重発火なし |
| **8.7 Player の統合** | Field / Battle の C++・Lua 混在、Role 別登録と入力 API、PlayerTest と本編の factory を接続。会話と死亡の割込みを追加 | Designer で Player を構成して保存。本編で戦闘往復、会話入力の消費、死亡優先、詠唱キャンセル、カメラ・HUD・MP 維持を確認 |
| **8.8 他 Role と整理** | Enemy / Companion の行動可否と必須遷移を分離し、対応済みプリセットから段階的に開放。移行手引きを作成 | 攻撃中・ノックバック中でも死亡を取りこぼさず、既存 AI と共存。全テスト、GL / VK の GameplaySmoke、Designer の手動確認 |

8.0〜8.2 は GUI を作らずに実行モデルを検証する。8.3〜8.5 で NPC の制作ループを完成させる。8.6 は NPC の UI 開発と独立して進められるが、8.7 は 8.5 と 8.6 の両方を前提とする。ノードグラフ編集、任意深さの階層、複数状態の同時実行、Lua 条件式、セーブ中の状態復元は今回の範囲外。
