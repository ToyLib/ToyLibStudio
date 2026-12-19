# Lua で OniTaiji の操作を変える

[Player.lua](../../Game/OniTaiji/Assets/Scripts/Player.lua) を開き、B と Y が返す技名を入れ替えてみましょう。

```lua
function onInput(self)
    if self:down("L2") then
        if self:pressed("X") then return "heal" end
        if self:pressed("B") then return "fire" end
        if self:pressed("Y") then return "slash" end
    elseif self:pressed("B") then
        return "release"
    end
end
```

保存して OniTaiji を起動し、敵をロックして L2+B で火球、L2+Y で剣を試します。
L2+X は回復、B 単独はロック解除です。複数のボタンを同時に押すと先に書いた条件が優先されます。
移動、ジャンプ、攻撃の可否、MP 消費や発動タイミングは C++ 側が管理します。

スクリプトはプレイヤー生成時に読み込みます。ビルド先のコピーを使う場合は
`Game/OniTaiji/Assets/Scripts/Player.lua` をそちらにも反映してください。
読み込みや実行に失敗するとログにエラーが出て、元の操作に戻ります。
`onInput` が何も返さない場合は技を要求しません。未定義の場合は元の操作を使います。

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
