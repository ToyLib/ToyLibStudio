# Phase 13.5　C++ と Lua で同じ Behavior を書く

[ロードマップ](behavior-roadmap.md) ｜ 設計と実装記録。コード例は要点を示す。実装と検証の対象は Studio 版 StarRelay。

## 実装結果

[操作ガイド](designers/character.md) と [生成手順](../../Game/StarRelay/README.md) を参照。旧状態定義と混ざらないよう Lua 宣言は KitGear/Scripts/Behaviors に分けた。登録の差分は JSON 全体を比較する。Designer の API Reference は Copy でコードをコピーし、編集位置に貼り付ける。サービス依存の Action は直接の Try を無効にし、Behavior からの要求は必要なサービス名とともに Rejected と表示する。

[本編テスト](../../tests/Smoke/StarRelaySmoke.cpp) はクリア経路を既定の言語、時間切れ経路を入れ替えた構成で実行する。[Designer テスト](../../tests/Smoke/DesignerRuntime.cpp) は同じボタン入力で要求順と採否、注視時間と復帰、個体間の分離を確認する。

## 方針

ゲーム開発者は C++ で Action の説明と処理を一度登録する。制作者は C++ または Lua で、それをいつ、どの順番で要求するかを書く。Designer では State ごとに実装を選ぶ。Lua ファイルを追加するたびに C++ の橋渡しクラスを書いたりゲームを再ビルドしたりする必要をなくす。

13.5 着手時は [Registry::Standard](../../ToyKit/src/KitCharacter/Module/CharacterRegistry.cpp) と 旧 RegisterDelivery（[現行の Delivery](../../Game/StarRelay/Scenes/Delivery.cpp)） が Action を登録し、Lua 用には別途 WelcomeAPI を公開している。[RunScene](../../Game/StarRelay/Scenes/RunScene.cpp) と Designer で Magnet の登録が重複する。まずこの二重管理を解消する。

## 名前と責務

| 現在 | 提案 | 意味 |
|---|---|---|
| BehaviorDefinition / character.behavior | StateGraph / character.stateGraph | 初期 State、State と Behavior の対応、遷移ルールをまとめる共有データ |
| BehaviorStateData / Link | StateDefinition / TransitionRule | 1 状態の設定と 1 遷移の条件・操作 |
| Registry / Entry | CharacterRegistry / BehaviorSpec | ゲーム別の登録先と、個別の振る舞いの仕様 |
| Action の関数型 | ActionHandler / ActionSpec | 実行関数と、公開 ID・適用条件・説明等の仕様 |
| Behavior / Context | Behavior / BehaviorContext | 1 状態の振る舞いと両言語に共通の操作 |
| LuaBehavior（通知用。後に削除） | LuaStateBehavior（新規） | 共通 Behavior を実装し Lua の関数を呼ぶアダプター |
| RuleBasedAgent / CharacterStateMachine | 維持 | 観測から遷移を提案する役と、状態・経過時間・復帰先を保持する役 |

CharacterRuntime が全体を所有する。シーンの所有用 IAgent と判断役の RuleBasedAgent は別物。旧ゲームを含む IAgent の改名は Phase 14 の撤去作業で扱う。Behavior Designer の画面名は維持し、State Graph と Behavior の編集領域を分ける。ToyKit.Idle のように同名の Action と Behavior は種類を明示して表示する。

## Action を一度登録する

```cpp
registry.RegisterAction({
    .id = "StarRelay.Magnet",
    .description = "磁石と無敵を発動する",
    .handler = {},
    .playerOnly = true,
    .requiresInput = false,
    .service = "StarRelay.Pulse"
});
```

- 登録時にゲーム ID と名前空間、重複、説明、ハンドラを検査する。Kit 標準も同じ経路を使う。公開 ID は両言語で共通。短縮名や Lua 専用の別名は作らない。
- 登録時にはシーンを保持しない。RunScene が実行時に Pulse サービスを提供し、ActionController がその実行関数を使う。プレビューでサービスがない場合は Rejected と理由を返す。偽の Action を登録しない。
- 両言語とも BehaviorContext.Request → ActionController → ActionHandler を通る。登録済み、役割に適合、キャラクターに装備済み、Behavior の requiredActions に宣言済みの範囲で要求できる。状態グラフ全体の必須 Action の和集合を保存・起動時に照合する。動的な ID も実行時に再検査する。
- 戻り値は Started、Unavailable（未装備・未宣言等）、Rejected（実行条件を満たさない）。履歴に State、Action、結果、理由を記録する。未知 ID は検証エラーとし、実行時に発覚した場合は Unavailable と診断を返す。
- 13.5 の要求は現行 5 種に合わせて ID と任意の入力だけに限定する。対象は Context が解決する。入力必須の Move は Input 中のみ有効。任意の C++ 型を渡す API、継続攻撃の競合・キャンセルは対象外。

## Behavior の共通仕様

| C++ | Lua | 呼び出し |
|---|---|---|
| Lifecycle(ctx, phase) | onEnter / onSuspend / onResume / onExit(self, ctx) | 同じ Phase から対応する関数を呼ぶ |
| Input(ctx, input) | onInput(self, ctx, input) | 現在の状態へ入力を配信 |
| Tick(ctx, dt) | onTick(self, ctx, dt) | 遷移適用後の状態を更新 |
| ctx.Request(id, …) | ctx:request(id, …) | 同じ判定と結果。Lua は結果名の文字列を返す |
| ctx.Elapsed(), ctx.Param(key) | ctx:elapsed(), ctx:param(key) | 状態の経過秒数、検証済みの引数 |

同じ入力を与えた場合の Courier の例。

```cpp
void Input(BehaviorContext& ctx, const InputState& input) override {
    ctx.Request("ToyKit.Move", &input);
    if (input.Pressed(InputAction::Confirm)) ctx.Request("ToyKit.Jump");
    if (input.Pressed(Button::North)) ctx.Request("StarRelay.Magnet");
}
```

```lua
local Courier = {}

function Courier:onInput(ctx, input)
    ctx:request("ToyKit.Move", input)
    if input:pressed("Confirm") then ctx:request("ToyKit.Jump") end
    if input:pressed("North") then ctx:request("StarRelay.Magnet") end
end

return Courier
```

Welcome も Lua だけで完結する。注視が終わっても状態を変えるかどうかは Agent の距離条件に従う。

```lua
local Welcome = {}

function Welcome:onEnter(ctx)
    ctx:request("ToyKit.Idle")
    self.duration = 1.5 * ctx:param("watchScale")
end

function Welcome:onTick(ctx, dt)
    if ctx:elapsed() < self.duration then ctx:request("ToyKit.FaceTarget") end
end

return Welcome
```

個体・State ごとに独立した self を生成し、Push / Pop では保持する。再入場時は C++ と同様に onEnter で初期化する。未定義のコールバックは省略可。誤記したフック名、型違い、モジュールの戻り値をロード時に検査する。ctx と input は呼出中だけ有効な読み取り専用ハンドルとし、保持後の利用はエラーにする。生の Character、Scene やポインタは Lua に渡さない。C++ も同じ公開操作だけでサンプルを実装する。

構文・依存・モジュール検証は交換前に済ませ、失敗時は旧版を保持する。実行時例外は該当 State の Lua 呼び出しを停止し、個体・State・ファイル・行・フックを表示する。実行済み Action を巻き戻したり同一フレームに再試行したりしない。Agent の遷移は継続し、再入場または再読込で再試行する。中断中の再読込制限は維持する。

## データと Designer

StarRelay は一括移行し、旧キーの併読は設けない。キャラクター v12 の stateGraph が KitGear/StateGraphs/<id>.json を指す。StateGraph は初版を v1 とする。以下は Receptionist の State 1 件の例。

```json
{
  "id": "Greeting",
  "behavior": "StarRelay.Welcome",
  "implementation": "Lua",
  "parameters": { "watchScale": 1.0 }
}
```

Behavior ID ごとに requiredActions と引数仕様を一つだけ保持する。この段階の StarRelay では `Behavior<WelcomeBehavior>().Lua("Behaviors/Welcome.lua")` で C++ と Lua の仕様を共有した。現在は [C++ 版の登録](../../Game/StarRelay/Scenes/Delivery.cpp) と [Gear 版の Lua 宣言](../../Game/StarRelayGear/KitGear/Scripts/Behaviors/Welcome.json) を別の作品で比較できる。Designer が新規作成する Lua は同名の JSON に ID、requiredActions、defaults を保存する。重複・仕様の上書き・ルート外参照・実装欠落はエラー。選択した実装が存在しない場合の自動切替はしない。ゲーム起動と Designer で同じローダーを使う。

Character Designer で State Graph と装備 Action を選ぶ。Behavior Designer で State、Behavior ID、実装言語、引数を選択する。新規 Lua では必須 Action を選び、宣言と雛形を同時作成する。共有先、未保存変更、プレビューの仕組みを維持する。Agent の遷移条件は引き続き C++ 登録とし、Lua から状態スタックを直接変更させない。

## ゲームを起動せず API を知るには

現在の Registry::ForProject はリンク済みのゲーム登録関数を使う。ゲームの実行中プロセスへの接続は不要。さらにゲームをリンクしていない環境にも、登録情報から次のファイルを生成して渡す。

| 利用先 | 手段 |
|---|---|
| Designer | ゲームのビルド時に登録処理だけを実行して KitGear/Generated/CharacterAPI.json を出力。未リンク時はこの一覧で検索・検証・雛形挿入を提供 |
| 外部エディタ | 同じ出力処理から LuaLS 用の型注釈付き BehaviorAPI.lua を生成。Action ID の文字列候補、引数、結果、フック例を補完。ゲームの読み込み対象から除外 |
| 実行中の Lua | ctx:actions() で宣言・装備済み ID の一覧、ctx:describe(id) で説明を取得。返すのはコピー。実行の成否は request の結果で判断 |
| 本編・実行プレビュー | リンク済みの実登録を使用。メタデータ単独では C++ の処理を実行できない |

一覧にはスキーマ版、ゲーム ID、Kit とゲームの区分、役割、必要な入力とサービス、説明、Behavior 仕様、遷移条件、共通フックを含める。Lua 宣言は編集時に別途走査して合成する。生成物はゲームのソースと一緒に共有し、CI で再生成差分を検査する。生成時に画面・アセット・シーンを要求しない。

リンク済みなら実登録を優先し、差異を警告する。未リンク時は生成時点の情報と明示し、異なるゲーム・非対応版の一覧は読まない。一覧がなければ Kit 標準のみ表示し、未解決のゲーム ID を消さず検証未完了とする。ゲーム切替時には索引と補完候補を破棄する。API パネルでは「ゲームに登録済み」「このキャラに装備済み」「この Behavior で宣言済み」を区別する。

## 実装順と完了条件

| 段階 | 作業と検証 |
|---|---|
| 13.5.0 | 用語・データを一括移行。StarRelay の 2 体、Designer、保存・再読込、C++ 出力、参照検証を更新。既存の動作を基準として記録 |
| 13.5.1 | ActionSpec とサービス注入に統一。Magnet の二重登録を撤去。未装備、入力欠落、クールダウン、プレビューのサービス欠落を検証 |
| 13.5.2 | 共通 Context と LuaStateBehavior を実装。テスト用 Action の登録 1 回で両言語から実行できること、個体分離、割り込み復帰、無効ハンドル、例外復旧を確認 |
| 13.5.3 | API 一覧・補完生成と Designer の言語選択・Lua 新規作成を実装。未リンク環境の参照、古い一覧、別ゲームへの切替、再ビルド不要の Lua 追加を検証 |
| 13.5.4 | Courier と Welcome を両言語で用意。Toby は C++、Master は Lua を初期選択とし、旧 WelcomeAPI を撤去。両方を入れ替えて同じ入力・距離・時間で比較 |

Phase 14 に進む条件は、State・Phase・Action の順序と結果、ジャンプ、磁石の消費回数、注視時間、標的消失時の復帰が両言語で一致すること。Studio 版 StarRelay の GL / Vulkan で、本編とプレビューをそれぞれ比較する。Magnet は本編で発動し、単体プレビューでは両言語とも同じ理由で拒否されることを確認する。
