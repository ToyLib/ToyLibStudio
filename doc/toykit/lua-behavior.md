# Lua の Behavior

Character Designer で書く StateBehavior の関数は [Lua API リファレンス](lua-api-reference.md) を参照してください。

[標準 Lua Behavior ライブラリ](behavior-library.md) から動作を選び、各 Lua のソースと設定を確認できます。

[StarRelayGear の Welcome](../../Game/StarRelayGear/KitGear/Scripts/Behaviors/Welcome.lua) では StateGraph の Behavior から `ctx:request("ToyKit.Idle")` のように登録済みの Action を要求する。[生成済みの型情報](../../Game/StarRelayGear/KitGear/Generated/BehaviorAPI.lua) で利用可能な Action を確認できる。

[OniTaiji の Momotaro](../examples/onitaiji-player.md) は Lua で入力を判定し、C++ の Action で技や演出を実行する。[NPC と Enemy](../examples/onitaiji-npc.md) は Lua から ctx:trait(key) で設定を読み、ctx:canSee() と ctx:distance() で標的の視認と水平距離を調べる。標的が無効なら距離は nil。

[Territorial](../../ToyKit/Assets/Behaviors/Territorial.lua) は `ctx:offsetDistance()` で自分から出現地点まで、`ctx:targetHomeDistance()` で標的から自分の出現地点までの水平距離を測る。後者は標的が無効なら `nil` を返す。

敵と仲間の `ctx:trait("healthRatio")` は、HP がなければ `nil`、満タンなら 1、残り HP が 0 なら 0 を返します。C++ では `ctx.Trait("healthRatio")` が返す `std::optional<float>` で有無を確認します。個体値の更新は同じコールバック内で反映されます。未知のキーを Lua で指定するとエラーになります。

```lua
local ratio = ctx:trait("healthRatio")
local low = ratio ~= nil and ratio <= ctx:param("lowHpRatio")
```

## ファイルを分ける

例えば `local rules = require("Rules")` は同じフォルダの `Rules.lua` が返したテーブルを取得する。名前は半角英数字とアンダースコアのみで、拡張子やパスは書かない。同じ Lua 環境では一度だけ実行される。

標準の [Lua Utilities](lua-utilities.md) は `local Timer = require("ToyKit.Utilities.Timer")` のように読み込む。
