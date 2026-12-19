# Lua で OniTaiji の操作を変える

[Player.lua](../../Game/OniTaiji/Assets/Scripts/Player.lua) を開き、関数 `attack` の中で B と Y が返す技名を入れ替えてみましょう。

```lua
local function attack(self)
    if self:pressed("X") then return "heal" end
    if self:pressed("B") then return "fire" end
    if self:pressed("Y") then return "slash" end
end
```

保存して OniTaiji を起動し、敵をロックして L2+B で火球、L2+Y で剣を試します。
L2+X は回復、B 単独はロック解除です。複数のボタンを同時に押すと先に書いた条件が優先されます。
スティック移動の物理処理、攻撃の可否、MP 消費や発動タイミングは C++ 側が管理します。

スクリプトはプレイヤー生成時に読み込みます。ビルド先のコピーを使う場合は
`Game/OniTaiji/Assets/Scripts/Player.lua` をそちらにも反映してください。
読み込みや実行に失敗するとログにエラーが出て、元の操作に戻ります。
`onInput` が何も返さない場合は技を要求しません。未定義の場合は元の操作を使います。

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
