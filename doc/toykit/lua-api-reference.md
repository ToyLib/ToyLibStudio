# Lua API リファレンス　StateBehavior

Character Designer の State に割り当てる Lua から、キャラクターの状態を調べて行動を要求するための手引きです。ゲームごとの Action は Designer の **Code → API Reference** と生成済みの型情報（[OniTaiji](../../Game/OniTaiji/KitGear/Generated/BehaviorAPI.lua)・[StarRelay](../../Game/StarRelay/Generated/BehaviorAPI.lua)）で確認できます。

| 分類 | 使うとき | 呼び出し方 |
|---|---|---|
| [C++ API](#c-api) | 距離や入力を取得する、移動や攻撃を要求する、イベントを発行する | エンジンが渡す `ctx` や `input` を使う。例 `ctx:distance()` |
| [Lua Utilities](#lua-utilities) | 距離を判定する、時間を計る、抽選する、行動の終了を待つ | `require` で読み込んだモジュールの関数を使う。例 `Distance.within(d, 5)` |

たとえば「5 m 以内なら対象を向く」という処理では、**距離の取得と向きの変更は C++ API、5 m 以内かの判定は Lua Utilities** が担当します。[動くコードから読む](#ケーススタディ) · [エラーを調べる](#トラブルシューティング)

## C++ API

[コールバック](#コールバック) · [距離と視認](#距離と視認) · [時間と設定値](#時間と設定値) · [行動の要求と追跡](#行動の要求と追跡) · [標準アクション](#標準アクション) · [入力](#入力) · [イベント](#イベント)

[エンジン側の実装](../../ToyKit/src/KitCharacter/Behavior/LuaStateBehavior.cpp)が Lua の関数を呼び出し、その引数として `ctx` や `input` を渡します。これらのメソッドは `require` なしでコロン（`:`）を使って呼び出します。

### C++ と Lua の対応

[BehaviorContext](../../ToyKit/include/KitCharacter/Behavior/CharacterBehavior.h) が両言語の判定を担当します。Lua の `ctx` と同じ操作を C++ からも呼び出せます。

| C++ | Lua | 戻り値・注意点 |
|---|---|---|
| `ctx.HasTarget()` / `ctx.CanSee()` | `ctx:hasTarget()` / `ctx:canSee()` | 対象の有効性と視認を別々に判定 |
| `ctx.Distance()` / `ctx.TargetHomeDistance()` | `ctx:distance()` / `ctx:targetHomeDistance()` | 無効な対象は `std::nullopt` / `nil` |
| `ctx.TargetId()` | `ctx:targetId()` | 対象の個体 ID。対象なしは 0 |
| `ctx.TargetAttackId()` | `ctx:targetAttackId()` | 対象ごとの攻撃番号。攻撃中以外は 0 |
| `ctx.TargetAttacking()` | `ctx:targetAttacking()` | 対象が攻撃中 |
| `ctx.TargetAttackActive()` | `ctx:targetAttackActive()` | 対象の攻撃判定が有効 |
| `ctx.TargetFacingMe()` | `ctx:targetFacingMe()` | 水平面で自分が対象の前方にいる |
| `ctx.GuardSucceeded(handle)` | `ctx:guardSucceeded(handle)` | 正常終了したガードで現在の対象からの攻撃を防いだ。履歴外は false |
| `ctx.OffsetDistance(x, z)` | `ctx:offsetDistance(x, z)` | 省略した座標は 0 |
| `ctx.Elapsed()` / `ctx.Param(key)` | `ctx:elapsed()` / `ctx:param(key)` | 経過秒数と設定値 |
| `ctx.Trait(key)` | `ctx:trait(key)` | HP がない場合の healthRatio は `std::nullopt` / `nil`。未知のキーは C++ で `std::out_of_range`、Lua で実行エラー |
| `ctx.GetInt(key)` / `ctx.SetInt(key, value)` | `ctx:getInt(key)` / `ctx:setInt(key, value)` | 未設定は `std::nullopt` / `nil` |
| `ctx.Actions()` / `ctx.Describe(id)` | `ctx:actions()` / `ctx:describe(id)` | C++ は一覧への参照と定義へのポインタ、Lua はテーブル。取得できない定義は `nullptr` / 戻り値なし |
| `auto [result, handle] = ctx.Request(id);` | `local result, handle = ctx:request(id)` | ハンドルがない場合は 0 / `nil` |
| `ctx.Status(handle)` | `ctx:status(handle)` | C++ は ActionRun、Lua は状態名・経過秒数・理由 |
| `ctx.Cancel(handle)` | `ctx:cancel(handle)` | 中断できたかどうか |
| `ctx.EmitSignal({.event=name, .scope=destination})` | `ctx:emitSignal(name, destination)` | 宛先は C++ の EventScope または Lua の文字列。省略時はイベント定義の既定値 |

### コールバック

ファイルの末尾でテーブルを返します。`function M:onTick(ctx, dt)` のようにコロンで定義すると、関数内の `self` はそのテーブルを指します。次の関数はすべて省略できます。`on` で始まる名前はコールバック用に予約されています。

| 関数 | 呼ばれるとき | 用途 |
|---|---|---|
| `M:onEnter(ctx)` | State に入る | タイマーやフラグを初期化する |
| `M:onTick(ctx, dt)` | State の更新時 | 判断と移動を行う。通常の更新では `dt` は前回からの経過秒数 |
| `M:onInput(ctx, input)` | 入力が渡されたとき | ボタンを調べて入力を Action に渡す |
| `M:onSuspend(ctx)` | Push で別の State に移り、現在の State が中断するとき | 中断時の処理を行う |
| `M:onResume(ctx)` | Pop で中断中の State に戻るとき | 再開時の状態を確認する |
| `M:onExit(ctx)` | State を終了するとき | 終了処理を行う |

**`ctx` と `input` は呼び出し中だけ有効です。** 次の更新で使う値は `self.timer` や `self.attack` に保存します。State をまたいで同じ個体の整数を共有するには `ctx:setInt` を使います。

### 距離と視認

距離はすべて XZ 平面上の水平距離です。対象がいない、非アクティブ、または倒れている場合は無効として扱います。

| 呼び出し | 戻り値 | 意味 |
|---|---|---|
| `ctx:hasTarget()` | 真偽値 | 視認できるかにかかわらず、有効な対象がいれば true |
| `ctx:distance()` | 数値または `nil` | 自分から対象まで。対象が無効なら `nil` |
| `ctx:targetHomeDistance()` | 数値または `nil` | **自分の出現地点**から対象まで。対象が無効なら `nil` |
| `ctx:offsetDistance(x, z)` | 数値 | 自分から、自分の出現地点に相対座標 (x, z) を足した地点まで。省略した座標は 0 |
| `ctx:canSee()` | 真偽値 | 有効な対象を視認できる場合に true |

例えば、縄張りの外に対象が出たかは `targetHomeDistance()`、自分が出現地点に戻ったかは `offsetDistance()` で調べます。[Territorial.lua](../../ToyKit/Assets/Behaviors/Territorial.lua) に両方を使った例があります。

### 時間と設定値

| 呼び出し | 戻り値 | 意味 |
|---|---|---|
| `ctx:elapsed()` | 数値 | 現在の State の経過秒数 |
| `ctx:param(key)` | 数値 | State の設定を反映した値。未定義のキーはエラー |
| `ctx:trait(key)` | 数値または `nil` | 個体の能力や現在の状態。利用条件は下表を参照 |
| `ctx:getInt(key)` | 整数または `nil` | 個体が持つ整数。未設定なら `nil` |
| `ctx:setInt(key, value)` | なし | 個体の整数を更新する。値は C++ の int に収まる Lua 整数 |

`key` は文字列です。`ctx:param("radius")` には State の上書き、選択した定義の既定値、Behavior 固有の既定値の順で値が適用されます。**API Reference → State parameters** で実効値を確認できます。

#### trait のキー

| キー | 利用条件と返り値 |
|---|---|
| `hasPatrol` | 巡回サービスがあれば 1、なければ 0。Lua では 0 も真なので `ctx:trait("hasPatrol") == 1` と比較する |
| `healthRatio` | HP 比率。満タンで 1、残り 0 で 0。値を取得できなければ `nil` |
| `meleeReach` | Enemy・Companion の近接攻撃が届く距離。有効な対象がいなければ 0 |
| `leaderGroundDrop` | 飛行可能な仲間の直下の地面 Y からリーダー直下の地面 Y を引いた値。下段にいると正、地面やリーダーが不明なら 0 |
| `leaderDistance` | Companion からリーダーまでの距離。リーダー不在なら -1 |
| `routeBlocked` | 地上追従の直進経路が遮られた場合は1。未設定の仲間は0。標準 FollowLeader は壁越しの待機を避けるために使う |

`healthRatio` 以外の取得できないキーはエラーです。例えば NPC に対して `leaderDistance` を呼んでも -1 は返りません。

### 行動の要求と追跡

| 呼び出し | 戻り値 | 用途 |
|---|---|---|
| `ctx:actions()` | 文字列の配列 | 現在の Behavior に許可された Action ID を列挙する |
| `ctx:describe(id)` | テーブルまたは値なし | 許可された Action の `description`、`requiresInput`、`ongoing`、`channels`、`priority` を取得する |
| `ctx:requestSlot(name, arg)` | `result, handle` | State のスロットを通じて Action を要求する。C++ は `ctx.RequestSlot(name, ...)`。引数は割り当て先に従う |
| `ctx:emitSignalSlot(name)` | なし | 宣言した Self 通知の名前を文字列リテラルで渡す。未割り当てなら発行しない。C++ は `ctx.EmitSignalSlot(name)` |
| `ctx:hasSlot(name)` | boolean | 任意スロットに割り当てがあるかを調べる。C++ は `ctx.HasSlot(name)` |
| `ctx:request(id, arg)` | `result, handle` | 行動を要求する。`arg` は省略可能で、必要に応じて入力、移動・モーション・ライトの設定テーブルを渡す |
| `ctx:status(handle)` | `status, elapsed, reason` | 状態名、経過秒数、理由の文字列を取得する。追跡できない場合は `"Unknown", 0, ""` |
| `ctx:cancel(handle)` | 真偽値 | 自分が開始した継続 Action の取り消しに成功すると true |

#### request の結果

- `"Started"` なら要求が成立しました。継続 Action は整数の `handle`、即時 Action は `nil` を返します。
- `"Unavailable"` なら、その Behavior の宣言またはキャラクターの登録に Action がありません。
- `"Rejected"` なら、対象・距離・入力などの開始条件、実行中の行動との競合、移動制限などを確認します。

`status` は実行中の `"Running"`、中断中の `"Suspended"`、完了の `"Completed"`、取消の `"Cancelled"`、失敗の `"Failed"`、追跡できない `"Unknown"` のいずれかです。**攻撃の開始と完了は別のタイミングです。** [攻撃完了の例](#攻撃完了時だけ通知する)で使い分けを確認できます。

### 標準アクション

以下は標準登録の一覧です。ID は `ctx:request("ToyKit.Idle")` のように指定します。移動を続けたい間は `onTick` で繰り返し要求します。継続 Action の `ToyKit.Melee` や `ToyKit.PlayMotion` は開始後にハンドルで追跡します。

| Action ID | 動作と第2引数 |
|---|---|
| `ToyKit.Idle` | 待機モーションを再生する |
| `ToyKit.PlayMotion` | Animation の割り当てキーを指定して再生する。例 `{name = "sit"}` |
| `ToyKit.RunToTarget` | 対象まで走り、停止距離で止まる。例 `{speed = 8, stopDistance = 2}` |
| `ToyKit.SetLight` | 自分のライトを即時に切り替える。例 `{name = "MasterSpot", enabled = false}` |
| `ToyKit.FaceTarget` | 対象の方を向く |
| `ToyKit.Patrol` | 設定した経路を巡回する。巡回サービスが必要 |
| `ToyKit.Flee` | 対象に背を向けて逃げる |
| `ToyKit.Strafe` | 対象の周囲を横移動する。`{x = -1}` と `{x = 1}` で方向を切り替える |
| `ToyKit.AdjustDistance` | 対象を向いたまま前後に移動する。例 `{stopDistance = 3, speed = 2}` |
| `ToyKit.WalkToOffset` | 出現地点からの相対座標へ歩く。例 `{x = 2, z = 0, speed = 2}` |

#### 割り当てたモーションを再生する

Behavior の `requiredActions` に `ToyKit.PlayMotion` を追加する。`name` は [CharacterDesigner の Animation](designers/character.md#モーションをアクションに割り当てる) に登録したキー。GLB 内のクリップ名は検索しない。標準のキーにはそのキャラクターで有効なものを使い、Player の設定があればそちらを優先する。

```lua
local result, handle = ctx:request("ToyKit.PlayMotion", {name = "sit", blendIn = 0.1})
if result == "Started" then self.rest = handle end
```

```cpp
auto receipt = ctx.Request("ToyKit.PlayMotion",
    toy::kit::runtime::MotionRequest{.name = "sit", .blendIn = .1f});
```

- `blendIn` は開始時の補間秒数で既定値は 0.1。`blendOut` は待機に戻るときの補間秒数で既定値は 0。どちらも有限の非負値を指定する。
- 既定の `loop = false` は一度再生して待機に戻る。1回だけ要求し、次の更新以降に `ctx:status(handle)` または `ctx.Status(receipt.handle).status` で完了を確認する。
- `loop = true` は繰り返し再生する。停止には `ctx:cancel(handle)` または `ctx.Cancel(receipt.handle)` を使う。状態の退出や被弾でも中断される。
- 再生中は Movement チャネルを使う。未登録のキーや不正な補間秒数には `Rejected` が返る。攻撃判定やダメージは発生しない。

#### ライトを切り替える

CharacterDesigner の **Appearance → Lights** でキャラクター内で一意の名前を付け、以下のように Action ID を直接書くと、Designer が保存時に `requiredActions` に追加する。状態に入ると点灯し、抜けると消灯する例。

```lua
return {
    onEnter = function(self, ctx)
        ctx:request("ToyKit.SetLight", {name = "MasterSpot", enabled = true})
    end,
    onExit = function(self, ctx)
        ctx:request("ToyKit.SetLight", {name = "MasterSpot", enabled = false})
    end
}
```

`name` は空でない文字列、`enabled` は真偽値が必須。存在しない名前には `Rejected` を返す。設定はその個体で次の変更まで持続し、保存した初期値には影響しない。C++ から直接切り替える場合は `character.SetLightEnabled("MasterSpot", false)` を使う。

#### Player 用

| Action ID | 動作と第2引数 |
|---|---|
| `ToyKit.Melee` | 近接攻撃が有効な Player で使用できる。ロックオンが有効なら対象を自動選択し、候補がなければ拒否する。引数不要。開始後はハンドルで追跡する |
| `ToyKit.Move` | 移動入力を反映する。`input` が必要 |
| `ToyKit.Jump` | 接地中など、条件を満たすとジャンプする |
| `ToyKit.SelectTarget` | `input` の L1 / R1 で対象を選択する。攻撃中は現在の対象を維持する |
| `ToyKit.LockTarget` | 候補をロックする。引数不要。標準 PlayerControl では L2 |
| `ToyKit.ReleaseTarget` | ロックを解除する。引数不要。ヒットストップ中も使用できる。標準 PlayerControl では B |

#### Enemy・Companion 用

| Action ID | 動作と第2引数 |
|---|---|
| `ToyKit.Chase` | 近接攻撃の間合いまで対象を追う |
| `ToyKit.Melee` | 射程内の対象に近接攻撃を開始する |
| `ToyKit.Retreat` | 戦闘対象から離れる |
| `ToyKit.Alert` | 対象を向いて警戒する |
| `ToyKit.Observe` | 対象を向いて様子を見る |
| `ToyKit.ReturnHome` | 出現地点に戻る |
| `ToyKit.FollowLeader` | **Companion 専用**。リーダーを追う。例 `{stopDistance = 2}` |

Designer はコードから Action ID を抽出し、保存時に JSON の `requiredActions` に反映します。ID を変数で指定したり、別モジュールから要求したりする場合は、[候補ごとの @action 注釈](designers/character.md#lua-で使用する-action)を追加します。

### 入力

`onInput(ctx, input)` では `input:pressed(button)` が押した瞬間、`input:down(button)` が押した瞬間と押している間に true を返します。

ボタン名は大文字小文字を区別します。決定・取り消しには `Confirm`・`Cancel` を使います。使用できる名前は `Confirm`、`Cancel`、`South`、`East`、`West`、`North`、`L1`、`L2`、`R1`、`R2`、`Start`、`Select`、`DPadUp`、`DPadDown`、`DPadLeft`、`DPadRight`、`LeftStickUp`、`LeftStickDown`、`LeftStickLeft`、`LeftStickRight`、`RightStickUp`、`RightStickDown`、`RightStickLeft`、`RightStickRight`、`L3`、`R3` です。

### イベント

`ctx:emitSignal(name, scope, payload)` はイベントを発行します。戻り値はありません。名前は登録済みの Category.EventName を指定します。第3引数は省略可能で、定義に合う真偽値・整数・浮動小数点数・文字列のテーブルを渡せます。毎回の更新で呼ぶと毎回発行されます。

| 第2引数 | 送信先 |
|---|---|
| 省略または `nil` | イベント定義の既定の送信範囲 |
| `"Self"` | 自分。次の Agent 判定で遷移条件に使う |
| `"Target"` | 現在の対象の Agent |
| `"Broadcast"` | 自分を含む同じシーンの全 Agent |
| `"Scene"` | 所属シーン。本編側で受け取る |
| `"Phase"` | 現在のフェーズ |
| `"Game"` | ゲーム全体 |

## Lua Utilities

[5種類の Lua モジュール](../../ToyKit/Assets/Scripts/Utilities)から、必要なものをファイルの先頭で読み込みます。`local Timer = require("ToyKit.Utilities.Timer")` と書くと、以降は `Timer.new(3)` のようにドット（`.`）で関数を呼べます。タイマーや抽選結果は個体ごとの `self` に保存します。

| モジュール | 主な呼び出しと結果 | 使用例 |
|---|---|---|
| Timer | `Timer.new(seconds)` で開始。`Timer.update(timer, dt)` は残り時間が正から 0 になった更新だけ true。`Timer.ready(timer)` は 0 の間ずっと true。`Timer.start(timer, seconds)` で再設定 | [見張り](#2秒間見えたら警報を出す) |
| Cooldown | Timer と同じ4関数に加え、`Cooldown.tryStart(timer, seconds)` は使用可能なときだけ true を返して再計測する | [通知の頻度](#通知を3秒に一度までにする) |
| Random | `Random.chance(p)` は確率 0〜1 の抽選、`Random.range(low, high)` は範囲内の数値、`Random.side()` は ±1、`Random.circle(r)` は円周上の x, z | [散歩](#散歩するか休むかを抽選する) |
| Distance | `Distance.within(d, r)` は半径以内か、`Distance.band(d, near, far)` は距離帯、`Distance.following(d, moving, start, stop)` は追従を続けるかを返す | [間合い](#間合いを保つ)・[追従](#仲間の追従を安定させる) |
| ActionWait | `ActionWait.poll(ctx, handle)` は C++ API の `ctx:status` を使い、待機の要否、状態、経過秒数、理由を返す。実行中と中断中は待機する | [攻撃の完了](#攻撃完了時だけ通知する) |

`require("Rules")` は Behavior と同じフォルダから事前に読み込んだ `Rules.lua` を使います。標準 Utility には必ず `ToyKit.Utilities.` を付けます。モジュール名は文字列で直接書きます。[関数の詳細と読み込み方法](lua-utilities.md)

Lua の標準ライブラリは基本関数の一部と `math`、`string`、`table`、`utf8` が使えます。`io`、`os`、`debug`、`loadfile`、`pcall` などは使えません。

## ケーススタディ

[Empty テンプレート](designers/character.md#lua-テンプレートから作る)で下書きを作り、**例を1つ選んでコード全体を置き換えます**。各例は単独で使えます。追加するパラメーターが必要なのは例2だけです。イベントで State を変えるには、同じ名前のイベントを受ける遷移も設定します。

| 目的 | C++ API の役割 | Lua Utilities |
|---|---|---|
| 1. [近くの対象を向く](#近くの対象を向く) | 距離の取得、向きの変更 | Distance |
| 2. [間合いを保つ](#間合いを保つ) | 設定の取得、前進と後退 | Distance |
| 3. [見張りが警報を出す](#2秒間見えたら警報を出す) | 視認、イベント発行 | Timer |
| 4. [通知の連発を防ぐ](#通知を3秒に一度までにする) | 距離の取得、周囲への通知 | Cooldown、Distance |
| 5. [散歩と休憩を切り替える](#散歩するか休むかを抽選する) | 移動、待機 | Random、Cooldown |
| 6. [仲間が追従する](#仲間の追従を安定させる) | リーダーとの距離の取得、追従 | Distance |
| 7. [攻撃が完了したら通知する](#攻撃完了時だけ通知する) | 攻撃の開始、状態の照会、イベント発行 | ActionWait |
| 8. [訪問回数を覚える](#訪問回数を覚える) | 個体の整数の読み書き | 使用しない |
| 9. [移動とジャンプを操作する](#移動とジャンプを操作する) | 入力の取得、移動とジャンプ | 使用しない |

### 近くの対象を向く

**NPC など、対象を設定できるキャラクター用。** 対象がいないと `ctx:distance()` は `nil` を返し、`Distance.within` は false を返します。

```lua
local Distance = require("ToyKit.Utilities.Distance")

---@type StateBehavior
local M = {}

function M:onTick(ctx, dt)
    ctx:request("ToyKit.Idle")
    local d = ctx:distance()        -- C++ API で測る
    if Distance.within(d, 5) then  -- Lua で判定する
        ctx:request("ToyKit.FaceTarget")
    end
end

return M
```

**確認**　Play で対象を近づけ、5 m ちょうどでも対象を向くことを確認します。視認できる場合に限るなら条件に `and ctx:canSee()` を加えます。

### 間合いを保つ

**対象を設定できるキャラクター用。** 作成時に **Parameter defaults** で `nearDist` を 3、`farDist` を 5 にします。下限を上限より小さく設定してください。

```lua
local Distance = require("ToyKit.Utilities.Distance")
local M = {}

function M:onTick(ctx, dt)
    local near, far = ctx:param("nearDist"), ctx:param("farDist")
    local band = Distance.band(ctx:distance(), near, far)
    if band == "near" or band == "far" then
        local goal = band == "near" and near or far
        ctx:request("ToyKit.AdjustDistance", {stopDistance = goal, speed = 2})
    else
        ctx:request("ToyKit.Idle")
    end
end

return M
```

**確認**　2 m なら 3 m まで後退、6 m なら 5 m まで前進します。3〜5 m は両端を含めて待機します。対象なしでは `band` が `nil` になり、同じく待機します。

### 2秒間見えたら警報を出す

**見張り役の NPC などに。** 見失った時点でタイマーを戻し、連続して見えた時間だけを計ります。

```lua
local Timer = require("ToyKit.Utilities.Timer")
local M = {}

function M:onEnter(ctx)
    self.watch = Timer.new(2)
end

function M:onTick(ctx, dt)
    if not ctx:canSee() then
        Timer.start(self.watch, 2)
    elseif Timer.update(self.watch, dt) then
        ctx:emitSignal("Patrol.Spotted")
    end
end

return M
```

**確認**　1 秒で一度見失うと、再発見から 2 秒後に `Patrol.Spotted` が発生します。視認が続いても発行は一度です。ここで `Timer.ready` を使うと、満了後は毎回 true になる点に注意してください。

### 通知を3秒に一度までにする

**周囲の仲間に危険を知らせる場合。** 受信側に `Patrol.Alarm` の遷移を設定します。Broadcast は自分にも届きます。

```lua
local Cooldown = require("ToyKit.Utilities.Cooldown")
local Distance = require("ToyKit.Utilities.Distance")
local M = {}

function M:onEnter(ctx)
    self.alarm = Cooldown.new()
end

function M:onTick(ctx, dt)
    Cooldown.update(self.alarm, dt)
    if Distance.within(ctx:distance(), 6) and Cooldown.tryStart(self.alarm, 3) then
        ctx:emitSignal("Patrol.Alarm", "Broadcast")
    end
end

return M
```

**確認**　初回は範囲に入るとすぐ発行し、同じ State にいる間は次の発行まで最低 3 秒空きます。範囲外でも時間は進みます。距離を先に調べるので、範囲外では新たな待ち時間が始まりません。

### 散歩するか休むかを抽選する

**移動できる NPC 用。対象は不要です。** 3 秒ごとに 70% の確率で歩きます。目的地は出現地点から半径 4 m の円周上です。

```lua
local Random = require("ToyKit.Utilities.Random")
local Cooldown = require("ToyKit.Utilities.Cooldown")
local M = {}

function M:onEnter(ctx)
    self.choice = Cooldown.new()
end

function M:onTick(ctx, dt)
    Cooldown.update(self.choice, dt)
    if Cooldown.tryStart(self.choice, 3) then
        self.goal = nil
        if Random.chance(0.7) then
            local x, z = Random.circle(4)
            self.goal = {x = x, z = z, speed = 2}
        end
    end
    if self.goal then
        ctx:request("ToyKit.WalkToOffset", self.goal)
    else
        ctx:request("ToyKit.Idle")
    end
end

return M
```

**確認**　確率を 1 にすると必ず移動を選び、0 にすると必ず待機します。目的地を `self.goal` に保持することで、次の抽選まで同じ地点に向かいます。

### 仲間の追従を安定させる

**Companion 専用。** リーダーから 6 m を超えて離れたら追従を始め、2 m 以内に戻ったら止まります。

```lua
local Distance = require("ToyKit.Utilities.Distance")
local M = {}

function M:onEnter(ctx)
    self.moving = false
end

function M:onTick(ctx, dt)
    local d = ctx:trait("leaderDistance")
    self.moving = Distance.following(d, self.moving, 6, 2)
    if self.moving then
        ctx:request("ToyKit.FollowLeader", {stopDistance = 2})
    else
        ctx:request("ToyKit.Idle")
    end
end

return M
```

**確認**　距離を 4 → 7 → 4 → 2 m と変えると、待機 → 追従 → 追従 → 待機になります。同じ 4 m でも直前の状態によって動作が変わります。リーダー不在時の -1 では待機します。

### 攻撃完了時だけ通知する

**Enemy・Companion 用。** 近接攻撃を開始できたらハンドルを保存します。中断中は待機し、取消や失敗の場合はイベントを発行しません。

```lua
local ActionWait = require("ToyKit.Utilities.ActionWait")
local M = {}

function M:onTick(ctx, dt)
    if self.attack then
        local waiting, status = ActionWait.poll(ctx, self.attack)
        if waiting then return end
        self.attack = nil
        if status == "Completed" then
            ctx:emitSignal("Patrol.AttackFinished")
        end
        return
    end
    local d = ctx:distance()
    if d and d <= ctx:trait("meleeReach") then
        local result, handle = ctx:request("ToyKit.Melee")
        if result == "Started" then self.attack = handle end
    end
end

return M
```

イベントで次の State に進むには、発行元の State に `Patrol.AttackFinished` を受ける遷移を設定します。遷移しなければ、次回以降の更新で再び攻撃を試みます。

### 訪問回数を覚える

**同じ個体が特定の State に何度入ったかを記録する例です。** 初期値は未設定または 0 とします。

```lua
local M = {}

function M:onEnter(ctx)
    local visits = (ctx:getInt("visits") or 0) + 1
    ctx:setInt("visits", visits)
    if visits == 3 then
        ctx:emitSignal("Patrol.ThirdVisit")
    end
end

return M
```

**確認**　別の State を経由して入り直し、3 回目だけ `Patrol.ThirdVisit` が発生することを確認します。Push から Pop で復帰すると `onResume` が呼ばれるため、回数は増えません。

### 移動とジャンプを操作する

**Player 専用。** 入力を受け取ったコールバック内で `input` を移動 Action に渡します。

```lua
local M = {}

function M:onInput(ctx, input)
    ctx:request("ToyKit.Move", input)
    if input:pressed("South") then
        ctx:request("ToyKit.Jump")
    end
end

return M
```

**確認**　South を押した瞬間だけジャンプを要求します。押し続けても再要求しません。実際にジャンプできるかは接地などの条件で決まります。

## トラブルシューティング

| 症状 | 確認すること |
|---|---|
| `C++ exception` | スタックトレースで呼び出したメソッドと作品側の例外メッセージを確認する。失敗した Behavior は再入場まで停止し、例外前の書き込みは残る |
| `Expired ToyKit.Context` | 前回の `ctx` を保存していないか。今のコールバックの引数を使う |
| `Unknown parameter` | **State parameters** にキーがあるか。テンプレートからコードだけを移した場合は既定値も登録する |
| `Unknown character trait` | キーの綴りと Role を確認する |
| 距離の比較でエラー | 対象なしの `nil` を先に判定する。例 `if d and d < 3 then` |
| Action が動かない | `request` の第1戻り値と **Play** の **Recent actions** を確認する。未宣言なら使用 ID を、拒否なら入力や対象、使用中のチャネルを確認する |
| コールバックが認識されない | 末尾の `return M` と関数名を確認する |
