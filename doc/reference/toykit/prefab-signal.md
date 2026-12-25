# Prefab の状態をシーンへ伝える

[ToyKit API](README.md) · [宣言索引](headers.md)

星を拾ったら得点を加算する例では、接触の検出、回収できるかの判定、画面の更新を分けます。

| 順番 | 担当 | 注意点 |
|---|---|---|
| 1 | [Prefab](02-kit-prefab.md) | 判定を持つ身体を用意し、追跡対象の Collider を決める |
| 2 | [Signal](04-kit-event.md) | OnCollision に Connect する。通知は接触中に繰り返され得る |
| 3 | [行動](03-kit-behavior.md) | 対象と回収済みフラグを確認し、二重加算を防ぐ |
| 4 | [シーン](01-kit-core.md) | 得点を保持し、[HUD](08-kit-hud.md) に反映する |

## 寿命の確認

[Signal.h](../../../ToyKit/include/KitEvent/Signal.h) の Emit は登録順にその場で実行します。通知中に同じ Signal の購読者を増やしたり、発行元を破棄したりせず、破棄は呼び出しから戻った後に行います。先に消える Actor を参照する場合は [ハンドルの解決](../../toykit/actor-lifecycle.md) を使います。

## シーンの切り替え

GameFlow の EmitSignal はフロー定義の遷移を選ぶ操作です。型付きの Signal に通知しても、自動的に別シーンへは移動しません。[フローの編集](../../toykit/designers/flow.md) でシーン ID と送信する名前を照合します。
