# Lua で OniTaiji の操作を変える

NPC にスクリプトを設定する場合は [Character Designer の Lua 手順](designers/character.md#lua-で-npc-を動かす) から始めてください。

[PlayerInput.lua](../../Game/OniTaiji/Assets/Scripts/PlayerInput.lua) を開き、関数 `attack` の中で B と Y が返す技名を入れ替えてみましょう。

```lua
local function attack(self)
    if self:pressed("X") then return "heal" end
    if self:pressed("B") then return "fire" end
    if self:pressed("Y") then return "slash" end
end
```

保存して OniTaiji を起動し、敵をロックして L2+B で火球、L2+Y で剣を試します。
L2+X は回復、B 単独はロック解除です。複数のボタンを同時に押すと先に書いた条件が優先されます。
技の設定や使用条件は[PlayerCombat.lua](../../Game/OniTaiji/Assets/Scripts/PlayerCombat.lua) の `skills` と `onAttack` で変更できます。

Toby の Field では C++ が入力を処理します。ロックオン後に Battle に入ると、[PlayerBattle.lua](../../Game/OniTaiji/Assets/Scripts/PlayerBattle.lua) が PlayerInput.lua を使います。上の変更は Battle で確認してください。常駐する Player.lua は個体生成時に読み込みます。ビルド先のコピーを使う場合は
`Game/OniTaiji/Assets/Scripts/` 以下の Lua ファイル一式 をそちらにも反映してください。
読み込みや実行に失敗するとログにエラーが出て、元の操作に戻ります。
`onInput` が何も返さない場合は技を要求しません。未定義の場合は元の操作を使います。

## 登録した API を調べる

Character Designer の **New Lua...** または **Edit Lua...** で **API Reference** を開く。
項目を展開すると引数、使うタイミング、説明が読める。**Copy example** で例をコピーできる。

| タブ | 利用する場所 | 主な項目 |
| --- | --- | --- |
| NPC | NPC の単一行動・ステート | 対象との距離、移動、idleClip、walkClip、数値パラメータ |
| Player Input | Player の現在のステート | onInput の入力関数、ボタン、モーション、Return values、共通の行動と数値パラメータ |
| Combat / Game | ゲームが別に読み込むスクリプト | ゲーム側の問い合わせと、Notify で発火する戦闘通知・演出 |

### Toby の Battle で火球を要求する

OniTaiji の Toby で Battle の Lua を開き、**Player Input → Return values** で `return "fire"` を確認する。
次は入力部分だけの例。既存の移動や対象選択も使う場合は、元の入力処理を残して条件を追加する。

```lua
function onInput(self)
    if self:isMovable() and not self:isHitStopping()
        and self:down("L2") and self:pressed("Y") then
        return "fire"
    end
end
```

OniTaiji の操作名は `slash`、`fire`、`heal`、`release`（ロック解除）。ゲーム側が対象、MP、待ち時間を確認する。
火球の生成は常駐する Player.lua の `onFire` 通知から `self.game:fireBall(25, 6)` を呼ぶ。
Battle の Lua にはこの関数は公開されない。

未登録の操作名を返すと、例えば `PlayerBattle.lua [Battle] onInput: unknown action 'fier'` と表示される。
そのスクリプトを停止し、OniTaiji では既定操作に戻る。登録のないゲームではステートの onInput は nil を返すか、戻り値を省略する。

### C++ で操作名と通知を登録する

- `api.Action("fire", "火球。対象が必要")` で onInput の戻り値を登録する。ゲーム起動時に Publish した一覧をステートの検証と表示で共有する。技の処理はゲーム側で実装する。OniTaiji では [InputCommands](../../Game/OniTaiji/Actors/PlayerScript.h) を登録と入力の解釈に使う。
- 通知専用の関数やイベントには Add や Event の末尾に `toy::kit::LuaAPIRegistry::Callback::Notify` を渡す。Add でイベント名も指定すると、その通知中だけ呼べる。指定例は同ファイルの fireBall と onFire を参照。

### C++ からゲームの関数を公開する

例えば得点を計算する関数を登録しておくと、Lua 側は計算式を知らずに結果を使える。

```cpp
#include "KitScript/LuaBehavior.h"

toy::kit::LuaAPIRegistry ScoreAPI()
{
    toy::kit::LuaAPIRegistry api;
    api.Add("score", {"points", "bonus"}, "ボーナス時は得点を倍にする",
            "onStart", "self.game:score(3, true)",
            [](float points, bool bonus) { return bonus ? points * 2 : points; });
    return api;
}
```

ゲームの起動登録時に `ScoreAPI().Publish("MyGame")` を一度呼ぶ。キーはプロジェクトのフォルダ名。
Studio と同じ実行ファイルに組み込んだゲームが公開した説明だけが表示される。
実際に使う個体には `toy::kit::LuaBehavior script(path, ScoreAPI());` として渡す。
キャプチャするオブジェクトは、その個体が使い終わるまで有効にしておく。

```lua
function onStart(self)
    self.score = self.game:score(3, true)
    print(self.score) -- 6
end
```

- `Add` の順番は関数名、引数名のリスト、説明、使用できるイベント名、使用例、C++ 関数。イベント名を空にすると任意のコールバックで使える。
- 引数と戻り値は `bool`、`int`、`float`、`std::string` に対応する。戻り値なしは `void`。整数には 6.0 のように整数で表せる値も渡せる。型や個数の違い、イベントの違い、C++ 例外は実行エラーになる。
- 実行中の個体に要求を送る関数は最初の引数に `toy::kit::LuaContext&` を取れる。Lua 側の引数には含まれない。呼び出し中だけ使う。
- `Event` で登録するのはイベントの説明と雛形。ゲーム側で `script.Notify("onScored", {points})` のように呼んだ時点で Lua が実行される。
- [OniTaiji の PlayerAPI](../../Game/OniTaiji/Actors/PlayerScript.h) は同じ登録方法で `fireBall` を追加する。既存の `self:spawnProjectile("FireBall", 25, 6)` も利用できる。どちらも発動要求を返し、最終的にゲーム側が火球を生成する。

### C++ から Lua の判断を受け取る

数値や設定表を返すコールバックには `LuaBehavior::Call` を使う。先頭の `self` は自動で渡される。
以下はゲーム側で MP の回復量を決める例。

```cpp
float amount = 0;
auto status = script.Call("onMpRegen", {dt, mp, maxMp},
    [&](const toy::kit::LuaResult& result) {
        return result.Number(amount) && amount >= 0;
    });
return status == toy::kit::LuaBehavior::CallStatus::Success ? amount : fallback;
```

- `Missing` はコールバック未定義、`Failed` はスクリプト停止中、実行エラー、または読み取り失敗。読み取り関数が false を返すとスクリプトが停止する。
- Lua が返した false はゲームが `IsFalse()` で解釈する。例えば技の見送りなら、正常な応答として読み取り関数は true を返す。
- 引数にはスカラーまたは文字列キーとスカラーの組からなる `LuaTable` を渡せる。戻り値の表を `Field` で読むとき、省略されたフィールドには既定値が残る。設定全体を一時変数に読み、成功時だけ反映する。`LuaResult` は読み取り中だけ有効。
- 通知中に演出を予約するには、登録した C++ 関数から `context.Response<T>()` にゲーム固有の応答を書き込む。1 回の `Notify` で共有する型は 1 種類。成功時だけ `Reaction::game` で受け取り、ゲームが実行する。実行エラー時には要求が破棄される。
- `AliasOnSelf("playEffect")` は登録済みの `self.game:playEffect` を旧形式の `self:playEffect` でも呼べるようにする。標準 API は上書きできない。

## ファイルを分ける

[Player.lua](../../Game/OniTaiji/Assets/Scripts/Player.lua) で入力、戦闘、[演出](../../Game/OniTaiji/Assets/Scripts/PlayerEffects.lua) を読み込みます。
例えば `local input = require("PlayerInput")` は同じフォルダの `PlayerInput.lua` が返したテーブルを取得します。
名前は半角英数字とアンダースコアのみで、拡張子やパスは書きません。
同じ Lua 環境では一度だけ実行され、プレイヤーを生成し直すと読み直します。文字列から実行する場合は使えません。

## プレイヤーの初期設定

`Player.lua` の `onPlayerStart` で最大 MP と通常時のアニメーション速度を指定します。
例えば次の設定では、開始時の MP と HUD の最大値がともに 120 になります。

```lua
function onPlayerStart(self)
    return { maxMp = 120, animationSpeed = 1.5 }
end
```

どちらも正の数を指定します。省略時の既定値は最大 MP が 100、速度が 1.5 です。
キャラクターの物理移動、ロック対象の検索、HP・MP の保持、衝突判定、描画と音声再生は C++ 側で処理します。

## プレイヤーの操作を変える

OniTaiji では `onInput` が A でジャンプ、L1/R1 で対象の切り替えを指示します。
例えば `move` の `self:pressed("A")` を `self:pressed("R2")` に変えると、ジャンプの割り当てを変更できます。

以下は C++ 側で `LuaBehavior::ReadPlayerInput` を使う場合の `onInput` 専用 API です。

| API | 内容 |
|---|---|
| `isMovable()` / `isHitStopping()` | 移動可能か、ヒットストップ中か |
| `isMoving()` / `isAirborne()` | 移動中か、上下方向の速度がゼロ以外か |
| `isTargetLocked()` | 入力開始時に対象をロックしているか |
| `jump()` | ジャンプと単発モーションを予約 |
| `playMotion("run")` | PlayerMotions のキーでクリップを指定。移動には idle、run、jump、lockOnMove を使用 |
| `tryLockOnTarget()` | ロックを予約。成功判定は次の入力時に確認 |
| `selectPrevTarget()` / `selectNextTarget()` | 前後の対象に切り替え |
| `releaseTarget()` | ロック解除。ヒットストップ中も使用可能 |

状態は入力開始時の値です。成功時にジャンプ、モーション、ロック、前後の対象変更、解除の順に反映し、
同じ操作を複数回指示しても実行は一度です。エラー時はこの表の予約を破棄します。

## 技と自然回復を調整する

例えば `skills` の `heal` を次のように変えると、MP を 15 消費して HP を 20 回復し、
火球と回復の両方が 3 秒間使えなくなります。

```lua
heal = { hitStart = 0.35, hitEnd = 0.55, mpCost = 15, cooldown = 3, heal = 20 },
```

`PlayerCombat.lua` の `M.onAttack(self, action, stats)` は技の設定テーブルを返します。技を見送る場合は
`false` を返します。例えば、満タンのときだけ回復を禁止するなら次の行を関数の先頭に入れます。

```lua
if action == "heal" and stats.hp == stats.maxHp then return false end
```

- `action` は `slash`、`fire`、`heal` のいずれかです。剣と火球ではロック成功後に呼ばれます。
- `stats` は判定時点の `hp`、`maxHp`、`mp`、`maxMp`、`magicReady`（共通の待ち時間が終了したか）のコピーです。
- `hitStart` と `hitEnd` はアニメーションの進捗で、範囲は `0 <= hitStart < hitEnd <= 1` です。剣では `range` と `approach` で射程と最大踏み込み距離を指定します。
- `clip` は再生するアニメーション番号です。使用中のモデルに存在する番号を指定してください。省略時は剣がキャラクターの攻撃モーション、火球が 15、回復が 14 です。魔法の発動通知もこの番号で照合します。`trail` は残像の有無を指定する真偽値です。
- `mpCost` と `cooldown`（秒）は 0 以上、`heal` は 0 以上の整数です。C++ が残量と待ち時間を再確認し、詠唱開始時に MP を消費します。回復と火球の発動は `hitStart` まで待ちます。
- `M.onMpRegen(self, dt, mp, maxMp)` は生存中に呼ばれ、今回加算する MP を返します。毎秒 6 回復させるには `return 6 * dt` と書きます。最大値は C++ で制限します。

省略した項目には技ごとの既定値を使います。実行エラーや不正な数値の場合はスクリプトを停止し、C++ の既定の動作に戻ります。

## LuaBehavior のコールバック

各個体が専用の Lua 環境と `self` テーブルを持ちます。次の関数はどれも省略できます。

| 関数 | 呼ばれるタイミング |
|---|---|
| `onStart(self)` | 初期化時。例として `self.speed = 2` のように状態を保存できます。 |
| `onInput(self)` | 入力処理時。`self:pressed("B")` は押した瞬間、`self:down("B")` は押している間に真になります。 |
| `onUpdate(self, dt)` | 更新時。`dt` は前回からの経過秒数です。 |

ターゲットを使う場合は C++ で `SetTarget(target.GetTargetHandle())` を呼びます。
OniTaiji のプレイヤーのロック対象は自動では渡されません。

```lua
function onUpdate(self, dt)
    local d = self:distanceToTarget()
    if d and d > 2 then
        self:lookAtTarget()
        self:moveForward(3)
    else
        self:stop()
    end
end
```

距離は XZ 平面で測ります。対象がいないときは距離を取得できません。
移動は更新ごとに最後の指示だけを反映し、速度に dt を掛けます。指示がない場合も移動しません。
アニメーションは `self:playAnimation(3)` のようにクリップ番号で指定します。

## 戦闘イベント

`PlayerEffects.lua` で各イベントの関数を編集できます。OniTaiji は Signal の値を次の関数に渡します。通知元のポインタは Lua に渡しません。

- `onAttackHit(self, damage, remainingHp)` は命中時に呼ばれます。`self:hitStop(0.08)` で自分の動きを 0.08 秒止めます。
- `onAttackReceived(self, damage)` は被弾時に攻撃値を受け取ります。ここでもヒットストップを指定できます。
- `onAttackActive(self, clip)` は判定開始時にクリップ番号を受け取ります。`false` を返すと詠唱中の魔法の発動を取り消します。消費済みの MP は戻りません。
- `onDefeated(self)` は撃破時に呼ばれます。詠唱と発動待ちの魔法は C++ 側で取り消されます。

## 火球・回復エフェクト・効果音

`onFire(self)` で `self.game:fireBall(25, 6)` と書くと、速度 25、ダメージ 6 の火球を出します。
`onHeal(self, amount)` の `self:playEffect("Heal")` は回復の光を生成します。
これらの関数で `false` を返すと火球または回復の演出を省略します。HP の回復は済んでいます。

`self:playSound("Shake", 0.5)` は音と音量（0～1、省略時は 1）を指定します。
使用可能な音は Attack、Shake、Hit、Cast、FireCast です。
剣を振るときは `onSlash`、詠唱開始時は `onHealCast` または `onFireCast`、火球の命中時は `onProjectileHit` が呼ばれます。
ひとつのイベントで同じ種類の指示を複数出すと、最後の指示だけを反映します。
