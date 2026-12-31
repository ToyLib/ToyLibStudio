# 会話演出から ToyLib へ移す機能

基準は `68839661` の [DialogueShot](../../../Game/OniTaiji/src/Field/FieldScene.cpp)。草原と雪原で師匠に話しかけたときの挙動を保ちながら、以下の順で小さく移す。各段階でゲームを起動できる状態にする。

## 1. 補間の進行とイージング（実装済み）

- [Easing.h](../../../ToyLib/include/Utils/Easing.h) の `Ease` に現在の曲線 `SmoothStep`（`t*t*(3-2*t)`）を追加した。既存の UI の既定値は維持する。
- [Tween.h](../../../ToyLib/include/Utils/Tween.h) の `toy::Tween` が経過時間、所要時間、進行度、完了判定を管理する。呼び出し側が毎フレーム更新し、カメラと振り向きの両方で使う。Actor の参照と完了後の処理は呼び出し側が持つ。
- 開始時はカメラ 0.6 秒、振り向き 0.3 秒。復帰は両方とも 0.6 秒を基本とし、早送り時は現在値から `0.6 * sqrt(カメラの補間係数)` 秒で戻す。
- 0 秒、時間超過、途中での反転、完了後の再更新は `RuntimeTests` で検証する。

`toy::Tween tween(0.6f, toy::Ease::SmoothStep);` で 0 から 1 への補間を開始する。毎フレーム `tween.Update(dt)` に秒数を渡し、`GetValue()` で曲線適用後の値を取得する。`GetProgress()` は線形の進行度で、完了判定には `IsFinished()` を使う。`Retarget(0.f, seconds)` で現在値から 0 に戻せる。所要時間が 0 以下なら即時に目標値に到達する。

## 2. カメラの軌道計算（実装済み）

- [CameraTransition.h](../../../ToyLib/include/Camera/CameraTransition.h) の `toy::CameraTransition path(startView, eye, target);` で軌道を作る。`path.ViewAt(tween.GetValue())` でビュー行列を求める。描画や Actor への依存はない。
- 現在の注視点、水平距離、高さ、最短方向の水平回転の補間を維持する。師匠をどちらから映すか、距離や高さをどう決めるかは演出側に残す。
- 始点と終点、角度が ±180 度をまたぐ場合、視線が鉛直に近い場合をテストする。復帰完了時は退避したビューをそのまま適用する。

## 3. 一時視点の開始・復帰・中断（実装済み）

- [CameraManager](../../../ToyLib/src/Camera/CameraManager.cpp) が[一時視点](../../reference/toylib/04-camera.md)を管理する。まず同時に一つを扱い、通常カメラの選択と追従状態を保持する。`Activate` による再選択は `OnActivated` で追従の初期位置を変えるため、復帰には使わない。
- ポーズ中も動く現在の `DialogueShot` から更新し、ビューの適用箇所を一本化する。ゲームの入力停止と終了通知は演出側で管理する。
- 通常終了と中断を区別する。復帰完了後に一度だけ終了を通知し、シーン破棄時は通知を破棄する。元カメラの登録解除、二重開始、途中キャンセルで古い参照を使わないことを確認する。

## 4. ToyKit とゲーム側の整理（実装済み）

- [KitScenario（会話演出） の DialogueShot](../../reference/toykit/09-kit-cutscene.md) に二人の構図、対象の寿命を確認する `TargetHandle`、振り向きと復帰の同期をまとめる。回転には既存の `Quaternion::Slerp` を使う。
- OniTaiji に師匠との距離判定、イベント ID、会話の開始、`GoSnow` と `GoField` の解釈を残す。ToyLib から ToyKit やゲームを参照しない。

## 5. ポーズ中の更新制御

[DialogueShot](../../reference/toykit/09-kit-cutscene.md) に参加する二人の待機モーションを実装済み。通常の Actor 更新を止めたまま、対象の骨格アニメーションだけを進める。

雪や周囲の NPC も動かす要件が出た時点で、[ポーズ中の更新順](../architecture/frame.md) と `UIScreen` への依存を再検討する。汎用タイムラインと多段カメラスタックは後続の検討事項とする。

## 各段階での確認

1. `cmake --build build --target GameApp ToyLibTests ToyKitTests StudioTests GameTests -j 8` と `ctest --test-dir build --output-on-failure` を実行する。カメラと時間のテストは [SceneTests.cpp](../../../tests/ToyKit/SceneTests.cpp) に追加する。
2. 草原と雪原で、二人が向き合い、会話と選択肢の間は構図が保たれることを確認する。
3. その場に残る、早送りする、再度話す、別のシーンに移る、の各経路でビューと二人の向きが復帰し、操作停止が残らないことを確認する。

### 演者の表示名

`IScene::CharacterDisplayName(id)` はプレイヤー定義、キャラクターカタログの順で表示名を探し、未設定なら ID を返す。手動登録した演者にも使える。`CharacterNames()` は自動登録した対象だけを列挙する。
