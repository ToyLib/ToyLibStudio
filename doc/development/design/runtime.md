# ToyLib と ToyKit の設計判断

[全体構成](../architecture/toylib-toykit.md) · [1 フレームの処理順](../architecture/frame.md)

現行実装で守っている条件と、変更後の確認方法をまとめます。過去の検討経緯は [GameFlow のレビュー](gameflow-review.md) と [Renderer のリファクタリング記録](renderer-refactor.md) に残しています。

## 暗転中にシーンの終了と初期化を別フレームに分ける

[GameFlow](../../../ToyKit/src/KitCore/Flow/GameFlow.cpp) の通常遷移は次の順に進みます。

```mermaid
stateDiagram-v2
    Running --> FadeOut
    FadeOut --> SwitchScene
    SwitchScene --> LoadScene
    LoadScene --> FadeIn
    FadeIn --> Running
```

旧シーンの終了時には Actor の破棄を予約します。コライダーの登録が残っている間に次のシーンを初期化すると、新旧のコライダーが同じ物理判定に参加し得ます。

| タイミング | 実行する処理 |
|---|---|
| 終了フレームの `SwitchScene` | 遷移用フックを外し、描画の完了を待って旧シーンをアンロードする |
| 同フレームの `ActorManager::Finalize` | 破棄予約済みの Actor を削除し、旧コライダーの登録を解除する |
| 次の更新の `LoadScene` | 次のシーンにフックを接続し、状態を `FadeIn` に進めてから `Init` を呼ぶ |

**変更後の確認**　同じ座標にコライダーがある二つのシーンを往復し、新シーン最初の物理判定に旧シーンのコライダーが残っていないことを確認します。初期化中に遷移を要求した場合は、通常状態に戻った後に処理されることも確認します。

## Actor 更新中の追加を保留する

[ActorManager](../../../ToyLib/src/Engine/Core/ActorManager.cpp) は更新対象を走査している間、生成した Actor を別のリストに入れます。これにより走査中のコンテナを変更せずに済み、生成元の更新順によって新しい Actor がその場で更新されることも防げます。

**変更後の確認**　Actor の更新から別の Actor を生成し、生成フレームの終了時にワールド変換が計算され、初回の更新は次フレームになることを確認します。

## カメラの視野で絞り込む前に影を集める

[FrameQueueBuilder](../../../ToyLib/src/Render/FrameQueueBuilder.cpp) は画面外から画面内に落ちる影を扱うため、通常描画のカリングに先立って影の描画項目を集めます。境界ボリュームがある場合は、各カスケードの視錐台とワールド AABB の交差を調べます。

**変更後の確認**　地面に影を落とす物体を置き、影が画面内に残るようにカメラを回します。物体が画面端を越えた瞬間に影まで消えないことを確認します。
