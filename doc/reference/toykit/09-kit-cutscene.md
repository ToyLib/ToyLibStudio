# KitScenario/Cutscene と会話演出

## 時間に沿って演出を組み立てる

[Cutscene](../../../ToyKit/include/KitScenario/Cutscene/Cutscene.h) をシーンのメンバに持ち、開始時に一度だけ手順を登録します。時間の単位は秒です。

```cpp
if (!mIntro.Started())
{
    mIntro.Shot(eye, target, .5f)
        .Wait(.5f)
        .Do([this]()
        {
            ShowMessage();
        })
        .WaitUntil([this]()
        {
            return IsMessageClosed();
        })
        .Tween(.4f, [this](float t)
        {
            SetFade(t);
        });
}
if (mIntro.Update(dt, *GetApp()->GetCameraManager(), mView))
{
    HoldCutsceneView(mView);
    EmitSignal("Intro.Finished");
}
```

- `Do` は音、モーション、配置変更などを一度実行します。`Tween` は経過率を渡し、終了値は 1 です。時間 0 の場合は終了値だけを渡します。
- `Shot` は一時視点を開始または更新します。補間は後続の処理と並行するため、カメラの移動を待つ場合は `Wait` を追加します。`WaitUntil` の条件が成立するまではカメラだけが進みます。
- `Update` はフレーム内の残り時間を次の手順に渡し、最後の手順が終わった時だけ true を返します。`Elapsed()` は条件待ちを除いた台本上の経過秒数です。
- 入力制御や会話、次のフェーズの選択はシーンが担当します。視点 ID は 0 で初期化し、終了時は次の演出に渡すか、`CancelTemporaryView` で復帰して 0 に戻します。演出中の視点の更新は KitScenario/Cutscene に任せます。
- コールバックは後のフレームでも有効な値を保持し、同じ台本への再入や変更は避けます。再編集には `Reset()` を使います。空の台本の `Update` は false を返します。

### 並列再生と終了

- `Parallel({shots, effects})` は未開始の台本を同時に開始し、全て終わると次へ進みます。各手順の境界で時間を分割し、同時刻の処理は登録順です。視点を操作する台本は一つにまとめます。条件待ちと並列の入れ子は各トラックに含められません。
- `HoldView()` は現在の構図を残して視点 ID を解放します。`ReturnView(seconds)` は元の視点に戻る時間も台本に含めます。どちらも省くと次の台本で同じ ID を使えます。
- `Skip(finalize)` は残りの手順を破棄し、初回だけ最終状態を適用して true を返します。最終画角や入力の処理は finalize にまとめ、通常終了と同じ完了通知を戻り値で判断します。
- F9 やリトライでは `Cancel(camera, view, releaseInput)` で視点を復元し、台本を初期化して入力解放処理を呼びます。完了通知は発生しません。
- 移動や向きは MovementUtil、モーションや会話開始、揺れは `Do`、会話終了待ちは `WaitUntil`、フェードは `Tween` を利用します。終了判定には `Update` の戻り値を使います。

## KitScenario の会話演出

[DialogueShot](../../../ToyKit/include/KitScenario/Dialogue/DialogueShot.h) は、配置済みの二人の `Prefab` を向かい合わせ、両者を映す視点に移動します。会話を閉じるときに `Return` を呼ぶと、二人の向きとカメラが元に戻ります。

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

全ロールで `ResolveMotions().idle` を使用します。`CharacterCreateInfo` を直接作る場合は `idleClip` に待機クリップ番号を設定します。未設定、明示的な再生停止中、単発モーション中は姿勢を保ちます。ポーズ中にも自身で更新される Actor は二重更新を避けるため対象外です。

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

`KitScenario/Cutscene/CutsceneView.h` の `toy::kit::cutscene::UpdateView(camera, id, dt)` は一時視点を更新し、復帰完了（`Restored`）または中断（`Inactive`）で参照渡しの ID を 0 にします。戻り値で両者を区別できます。演出を進める条件はシーン側で決めます。

連続する演出では `IScene::SetCutsceneActive(true)` で通常カメラを一時停止し、演出の最後に `SetCutsceneActive(false)` で再開します。シーンを終了しても停止を解除します。もともと無効だったカメラは有効にしません。カメラを切り替える場合は新しいカメラにも停止を適用してください。

会話の直前に `IScene::HoldCutsceneView(id)` を呼ぶと、現在の構図を保ったまま一時視点を解放し、ID を 0 にします。その構図が次の会話の開始・復帰位置になります。

`BeginPhase(phase)` はフェーズ変更時に台本をリセットし、登録が必要なときだけ true を返す。`Phase()` は登録中のフェーズ名を返す。`Cancel(camera, view)` は視点を解放して ID と台本を初期化する。入力復帰処理は省略できる。

`ShotOffset` は座標を Vector3 に変換する。`StageShot` と `AppendShots` は原点を加えて単一または複数のショットを登録する。

Follow(seconds, sample) は進捗 0〜1 で演者を更新し、返された視点位置と注視点を同じフレームに反映する。Shot の補間時間は維持され、視点取得に失敗しても sample は実行される。

追従は npcShots / objectShots で宣言し、AppendShots の ShotPlayback に再生中有効な配置と対象更新関数を渡す。キューの前後でも SampleShot はショット全体の進行率とカット開始からの秒数を使う。StageShot は固定視点専用。

CancelView はタイムラインを保持して一時視点を解放し、ID をクリアする。移動中の画角は Follow で更新し、ブレンドを毎フレーム開始し直さない。
