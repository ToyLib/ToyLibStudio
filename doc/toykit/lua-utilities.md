# Lua Utilities

Lua で実装されたモジュールを `require` で読み込みます。エンジンから渡される [C++ API](lua-api-reference.md#c-api) と組み合わせる例は [ケーススタディ](lua-api-reference.md#ケーススタディ) を参照してください。

[標準 Lua Behavior](behavior-library.md) とゲーム独自の StateBehavior で使える共通関数です。例えば、Enemy・Companion が対象の近くにいる間だけ、最短 2 秒間隔で判断を行う場合は次のように書けます。

```lua
local Cooldown = require("ToyKit.Utilities.Cooldown")
local Distance = require("ToyKit.Utilities.Distance")
local Watch = {}

function Watch:onEnter()
    self.check = Cooldown.new()
end

function Watch:onTick(ctx, dt)
    Cooldown.update(self.check, dt)
    if Distance.within(ctx:distance(), 5) and Cooldown.tryStart(self.check, 2) then
        ctx:request("ToyKit.Observe")
    end
end

return Watch
```

この例では最初の判定をすぐに行い、対象が離れている間も時間を進めます。Behavior の `requiredActions` に `ToyKit.Observe` を登録してください。Action の終了を起点に次の待ち時間を計る例は [AggressiveMelee.lua](../../ToyKit/Assets/Behaviors/AggressiveMelee.lua) にあります。

## 関数一覧

時間の単位は秒です。タイマーは個体ごとに `self` に保存し、時間を進めるフレームごとに一度だけ `update` を呼びます。

| モジュール | 関数と戻り値 |
|---|---|
| [IdleVariation](../../ToyKit/Assets/Scripts/Utilities/IdleVariation.lua) | `new(actions, low, high, mode, randomFirst, avoidRepeat)` で個体ごとの休憩状態を作る。actions は ctx を受け取り結果とハンドルを返す関数の配列。`tick(state, ctx, dt, idle)` で待機と再生を進め、`cancel(state, ctx)` で進行中の休憩を中断する。 |
| [Timer](../../ToyKit/Assets/Scripts/Utilities/Timer.lua) | `new(seconds)` は残り時間を持つテーブルを作る。省略時は 0。`start(timer, seconds)` で再設定する。`update(timer, dt)` は残り時間が正から 0 に変わったときだけ true。`ready(timer)` は 0 の間ずっと true。 |
| [Cooldown](../../ToyKit/Assets/Scripts/Utilities/Cooldown.lua) | Timer と同じ関数に加え、`tryStart(timer, seconds)` で使用可能なときだけ計測を開始して true を返す。待機中は残り時間を変えず false を返す。 |
| [Random](../../ToyKit/Assets/Scripts/Utilities/Random.lua) | `range(low, high)` は範囲内の乱数、`chance(p)` は確率 p（0〜1）の抽選結果、`side()` は -1 または 1、`circle(radius)` は XZ 平面の円周上の相対座標 x, z を返す。 |
| [Distance](../../ToyKit/Assets/Scripts/Utilities/Distance.lua) | `within(d, radius)` は半径以内で true。`band(d, near, far)` は "near"、"inside"、"far" を返し、両端を "inside" に含める。対象なし（nil または負値）ならそれぞれ false、nil。`following(d, moving, start, stop)` は停止中なら開始距離を、追従中なら停止距離を超えている間 true。 |
| [CombatReaction](../../ToyKit/Assets/Scripts/Utilities/CombatReaction.lua) | 防御と回避の[反撃条件と待ち時間](behavior-phase5.md)を共通管理する。 |
| [ActionWait](../../ToyKit/Assets/Scripts/Utilities/ActionWait.lua) | `poll(ctx, handle)` は待機の要否、状態、経過時間、終了理由を返す。Running と Suspended では待機を続ける。ハンドルがなければ false, "Unknown" を返す。 |

## 飛行状態

飛行設定のあるキャラクターは `local Flight = require("ToyKit.Utilities.Flight")` を読み込み、`ctx:trait("flight")` と比較できます。

| 定数 | 意味 |
|---|---|
| Flight.Grounded | 接地中 |
| Flight.Adjusting | 離陸中または地表に合わせて高度調整中 |
| Flight.AtAltitude | 目標高度に到達 |
| Flight.Descending | 着地に向けた降下中または自由落下中 |

高度制御による昇降中は行動の Tick が止まります。状態遷移と常駐処理は続きます。

## モジュールの読み込み

- `require("ToyKit.Utilities.Timer")` は [標準の Utilities フォルダ](../../ToyKit/Assets/Scripts/Utilities) を参照します。`require("Timer")` は Behavior と同じフォルダの Timer.lua を参照します。読み込み結果は Lua 環境ごとにそれぞれの名前で保持されます。
- Character Designer の **Convert to Lua** でプリセットを複製しても標準の参照は維持されます。共通関数を更新すると複製した Behavior にも反映されます。
- `CharacterResolver` は定義解決時に、Behavior と同じフォルダと標準 Utilities フォルダの直下から、モジュール名として有効な通常の `.lua` ファイルをまとめて読み込みます。入れ子の依存や関数内で初めて呼ぶ `require` も、この時点のソースを使います。ファイルを変更した場合はプレビューの再読み込みかシーンの定義更新を行ってください。
- C++ から直接使う場合は `CharacterDefinitions::Modules(local, utilities)` の戻り値を `LuaEngine::LoadSource(source, name, modules)` に渡します。空のパスを指定したフォルダは対象外です。第 3 引数を省略すると `require` は登録されません。未登録の名前や循環参照は `require` の実行時にエラーになります。
- 新しい Utility は英数字と下線の 1〜128 文字で命名し、ファイル名と大文字小文字を合わせてください。Utility 内の依存も `require("ToyKit.Utilities.Timer")` のように文字列で明記します。
