# Lua の Behavior とゲーム API

Character Designer で書く StateBehavior の関数は [Lua API リファレンス](lua-api-reference.md) を参照してください。

[標準 Lua Behavior ライブラリ](behavior-library.md) から動作を選び、各 Lua のソースと設定を確認できます。

[StarRelay の Welcome](../../Game/StarRelay/Scripts/Behaviors/Welcome.lua) では StateGraph の Behavior から `ctx:request("ToyKit.Idle")` のように登録済みの Action を要求する。[生成済みの型情報](../../Game/StarRelay/Generated/BehaviorAPI.lua) で利用可能な Action を確認できる。

[OniTaiji の Toby](../examples/onitaiji-player.md) は入力、技、演出まで C++ で実装している。[NPC と Enemy](../examples/onitaiji-npc.md) は Lua から ctx:trait(key) で設定を読み、ctx:canSee() と ctx:distance() で標的の視認と水平距離を調べる。標的が無効なら距離は nil。

[Territorial](../../ToyKit/Assets/Behaviors/Territorial.lua) は `ctx:offsetDistance()` で自分から出現地点まで、`ctx:targetHomeDistance()` で標的から自分の出現地点までの水平距離を測る。後者は標的が無効なら `nil` を返す。

敵と仲間の `ctx:trait("healthRatio")` は、HP がなければ `nil`、満タンなら 1、残り HP が 0 なら 0 を返します。C++ では `ctx.Trait("healthRatio")` が返す `std::optional<float>` で有無を確認します。個体値の更新は同じコールバック内で反映されます。未知のキーを Lua で指定するとエラーになります。

```lua
local ratio = ctx:trait("healthRatio")
local low = ratio ~= nil and ratio <= ctx:param("lowHpRatio")
```

以下は従来の LuaBehavior でゲーム固有のコールバックを扱う方法。OniTaiji の NPC については [Character Designer の手順](designers/character.md#lua-で使用する-action) を参照。

## 登録した API を調べる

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
- ゲーム固有の関数は `self.game:score(3, true)` のように呼び出す。標準操作は `self:jump()` のように呼び出す。

## ファイルを分ける

例えば `local rules = require("Rules")` は同じフォルダの `Rules.lua` が返したテーブルを取得する。名前は半角英数字とアンダースコアのみで、拡張子やパスは書かない。同じ Lua 環境では一度だけ実行される。

標準の [Lua Utilities](lua-utilities.md) は `local Timer = require("ToyKit.Utilities.Timer")` のように読み込む。

## LuaBehavior のコールバック

各個体が専用の Lua 環境と `self` テーブルを持ちます。次の関数はどれも省略できます。

| 関数 | 呼ばれるタイミング |
|---|---|
| `onStart(self)` | 初期化時。例として `self.speed = 2` のように状態を保存できます。 |
| `onInput(self)` | 入力処理時。`self:pressed("B")` は押した瞬間、`self:down("B")` は押している間に真になります。 |
| `onUpdate(self, dt)` | 更新時。`dt` は前回からの経過秒数です。 |

ターゲットを使う場合は C++ で `SetTarget(target.GetTargetHandle())` を呼びます。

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
