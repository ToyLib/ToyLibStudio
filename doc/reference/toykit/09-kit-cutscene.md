# KitScenario の会話演出

[DialogueShot](../../../ToyKit/include/KitScenario/DialogueShot.h) は、配置済みの二人の `Prefab` を向かい合わせ、両者を映す視点に移動します。会話を閉じるときに `Return` を呼ぶと、二人の向きとカメラが元に戻ります。

## シーンから使う

`DefineUI()` で `mShot = CreateActor<toy::kit::DialogueShot>();` としてシーンに一つ作成します。イベントの発火条件、会話の内容、終了後の移動先はシーン側で決めます。

```cpp
// first と second は会話する二人の Prefab&。
if (!mShot->Begin(first, second)) return;
mDialogue->Show("次の村まで一緒に行こう。", [this] {
    mShot->Return([this] { RequestChange("Village"); });
});
```

- `Begin` は会話 UI を開く前に呼びます。既に別の一時視点を使用中の場合や同じ対象を二人に指定した場合は失敗します。
- `IsPlaying()` は復帰が終わるまで真です。演出は UI スタック上で入力を占有し、通常のゲーム更新を一時停止します。毎フレームの更新は ActorManager が行います。
- その場に残る場合は `Return()` だけで復帰できます。早送り時は現在の補間位置から戻ります。
- シーンの `UnloadScene()` やシナリオ開始失敗時には `Cancel()` で即座に復元します。中断時は完了コールバックを呼びません。

## 会話中のモーション

`ToyKit.Dialogue` で会話状態へ遷移したキャラクターは、会話終了まで単発の身振りやループの演技を継続します。台本専用の演者は `Character::SetDialogueMotionEnabled(true)` で同じ動作を選べます。演技を終えて通常の会話に戻すときは `false` を指定します。会話ショットに参加している間だけ骨格を更新し、物理や AI は停止したままです。

### 通常の待機モーション

会話中はカメラの移動、選択肢の表示、復帰を通じて、二人の `Prefab::UpdatePausedIdle(dt)` を呼びます。通常の Actor 更新は停止したままです。`Character` は骨格アニメーションだけを進め、走行などのループ再生からは 0.15 秒で待機に切り替えます。

プレイヤーは `ResolvePlayerMotions().idle`、NPC は `motions.idle` を使用します。`CharacterCreateInfo` を直接作る場合は `idleClip` に待機クリップ番号を設定します。未設定、明示的な再生停止中、単発モーション中は姿勢を保ちます。ポーズ中にも自身で更新される Actor は二重更新を避けるため対象外です。

## 構図を調整する

`Begin(first, second, desc)` の第3引数に `toy::kit::DialogueShotDesc` を渡せます。位置は二人の中点を基準とするワールド単位です。

| 項目 | 既定値 | 用途 |
|---|---|---|
| sideDistance | 4.5 | 二人を結ぶ線から横に離す距離。二人目の正面が見えやすい側を選択 |
| towardFirst | 2.2 | 一人目の方向に寄せる距離 |
| eyeHeight | 2.1 | カメラの高さ |
| targetHeight | 1.25 | 注視点の高さ |
| duration | 0.6 | 片道の秒数。振り向きは最初の半分で完了 |

実際のシナリオとの連携は [OniTaiji の FieldScene](../../../Game/OniTaiji/src/Field/FieldScene.cpp) を参照してください。

## イベント用の一時視点

`KitScenario/CutsceneView.h` の `toy::kit::cutscene::UpdateView(camera, id, dt)` は一時視点を更新し、復帰完了（`Restored`）または中断（`Inactive`）で参照渡しの ID を 0 にします。戻り値で両者を区別できます。演出を進める条件はシーン側で決めます。

連続する演出では `IScene::SetCutsceneActive(true)` で通常カメラを一時停止し、演出の最後に `SetCutsceneActive(false)` で再開します。シーンを終了しても停止を解除します。もともと無効だったカメラは有効にしません。カメラを切り替える場合は新しいカメラにも停止を適用してください。

会話の直前に `IScene::HoldCutsceneView(id)` を呼ぶと、現在の構図を保ったまま一時視点を解放し、ID を 0 にします。その構図が次の会話の開始・復帰位置になります。
