# 1 フレームの処理順

[全体構成](toylib-toykit.md) · [設計判断](../design/runtime.md)

[Application.cpp](../../../ToyLib/src/Engine/Core/Application.cpp) の `RunLoop` を起点に、通常時の主要な呼び出しを示します。ゲーム側は [OniTaiji](../../../Game/OniTaiji/src/GameApp.cpp) の例です。

```mermaid
sequenceDiagram
    participant A as Application
    participant U as UIStack
    participant M as ActorManager
    participant G as GameApp / GameFlow
    participant P as PhysWorld
    participant D as IApplicationUI（任意）
    participant R as Renderer
    A->>U: ProcessInput(state)
    U-->>A: uiCaptured
    A->>M: ProcessInput(state, uiCaptured)
    A->>G: ProcessInput(state)
    A->>U: IsGamePaused()
    U-->>A: uiPaused
    Note over A: 時刻を更新
    A->>G: UpdateGame(dt) → GameFlow.Update(dt)
    A->>P: Test()
    A->>M: Update(dt, uiPaused)
    A->>M: Finalize()
    Note over A: 音声・統計を更新
    opt UI 登録時
        A->>D: Update() → Render() で描画データを準備
    end
    A->>R: Draw(overlay)
    Note over R: ゲーム描画 → UI → フェード
    opt 追加描画あり
        R->>D: Submit()
    end
    Note over R: EndFrame
```

**物理判定はゲーム更新の後、Actor 更新の前です。** Actor の `Update` で移動した結果を調べる場合、そのフレームの `Test()` はすでに終了しています。移動前後の位置と次回の判定を照らし合わせてください。

## Actor が更新され始めるタイミング

[ActorManager.cpp](../../../ToyLib/src/Engine/Core/ActorManager.cpp) では、追加した時点によって最初の更新が変わります。通常のアクティブな Actor を想定します。

| 追加した場所 | 同じフレームでの扱い |
|---|---|
| ActorManager の入力配布中 | 配布開始時の件数でループするため、その入力は届かない。後続の更新には参加する |
| ゲーム側の `UpdateGame` | 物理判定と Actor 更新より前に登録される |
| ActorManager の `Update` 中 | 保留リストに入り、`Finalize` でワールド変換を計算して合流する。初回更新は次回以降 |

`Finalize` は合流後に `Dead` の Actor を削除します。シーンをまたぐ場合は [Actor のライフサイクル](../../toykit/actor-lifecycle.md) も参照してください。

## 入力とポーズの切り分け

| 条件 | Application が続ける処理 |
|---|---|
| UI が入力を消費した | 通常 Actor への配布を抑え、`AlwaysReceiveInput` が有効な Actor とゲーム側の入力フックには渡す。UIScreen は UIStack が担当する |
| UI がゲームを一時停止した | 時刻更新と物理判定を休止する。`UpdateGame` は呼ばれ、UIScreen と `UpdateWhilePaused` が有効な Actor は更新対象に残る。`Finalize` と描画も続く |
| `mIsPause` が有効 | `UpdateFrame` が時間計算後に戻るため、`Finalize` も行わない。ループ側の入力と描画は続く |

`uiPaused` は `UpdateGame` より前に一度取得されます。ゲーム更新中にメニューを開いたときは、そのフレームの物理判定と Actor 更新に渡る値を確認してください。
