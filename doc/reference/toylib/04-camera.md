# 第4章 Camera

[機能目次](README.md) · [宣言索引](headers.md) · [RAW 教材](../../toylib/README.md)

カメラは Actor に取り付ける Component です。追従、周回、定点の各方式から選び、`CameraManager` で表示に使うカメラへ切り替えます。

## カメラの選択

| API | 挙動 |
|---|---|
| `Application::GetCameraManager()` | アプリケーションのカメラ管理を取得します。 |
| `CameraManager::Activate(camera->Handle())` / `GetActiveCamera()` | 表示に使うカメラを切り替え、現在のカメラを取得します。 |
| `CameraComponent::UpdateCamera(deltaTime)` | 独自カメラで視点の更新を実装するフックです。 |
| `CameraComponent::OnActivated(...)` | 切り替え時に呼ばれます。派生カメラが以前の視点を引き継ぐために使えます。 |

カメラ Component は生成時にマネージャーへ登録されます。Component の寿命は取り付け先の Actor が管理します。

[CameraManager.h](../../../ToyLib/include/Camera/CameraManager.h) · [CameraComponent.h](../../../ToyLib/include/Camera/CameraComponent.h)

フレームをまたいで選択を保存するときは `ActiveHandle()` を使います。
`Resolve(handle)` は破棄済みなら `nullptr` を返し、`Activate(handle)` は現在の選択を維持して失敗します。
`Activate({})` で選択を解除できます。同じカメラの再指定では補間を初期化しません。

## 周回カメラの距離と切り替え

`OrbitCameraComponent::SetDistanceScale(scale)` は、視点の高さから決まる距離に正の倍率を掛けます。既定値は 1 です。壁までの距離はワールド座標で判定します。

同じ Actor の Follow から Orbit に切り替えた直後に `InheritView(eye, target)` を呼ぶと、視点と注視点の相対位置を引き継ぎます。カメラ操作を再開すると通常の周回に滑らかに戻ります。壁や床に接近した場合は遮蔽や床の補正が優先されます。投影行列は変更しません。ToyKit の標準プレイヤーはロックオン解除時にこの処理を行います。

## 視点の反映

独自カメラの `UpdateCamera` では `SubmitPose({eye, target, up})` を呼びます。
`CameraPose` は視点と注視点が一致した場合や視線が上方向と重なった場合もビュー行列を作れます。
カメラが選択中かつ有効で、一時視点がないときに CameraManager が描画へ反映します。
音声リスナーは Actor 更新後の逆ビュー行列を使います。

エディタなどで行列を直接指定する場合は `SetManualView(view)` を使います。
即時に反映され、選択中のカメラが次に更新されると上書きされます。
一時視点の使用中や描画先が未接続のときは false を返します。

F4 の Camera タブでは Current view に表示中の位置と向き、Cameras に通常カメラの位置・注視点・距離を表示します。
`Camera Preview` は初期状態でオンです。俯瞰図と側面図の表示中は、視錐台とマーカーの位置を最大毎秒30回更新します。
Follow と Orbit では壁判定と空中の高さ制御の設定も確認できます。

- Top は上が +Z、右が +X の俯瞰図です。Side は上が +Y、右が視線の水平方向です。真上・真下の視点では右を +Z とします。
- 水色は表示中の視点・視線・視野です。黄色は選択カメラの注視点、緑の輪は所有 Actor です。会話や編集中は通常カメラの注視点が視線から外れることがあります。
- Grid は一目盛りのワールド座標での長さです。視野は注視点までの距離の 1.25 倍（距離が取れない場合は 10）までを投影します。Preview depth は図の奥行きで、実際の遠クリップ距離とは独立しています。
- Yaw は +Z から +X 方向、Pitch は水平から上向きを正として度で表示します。透視投影時は水平・垂直の視野角も度で表示します。

## 会話や演出用の一時視点

`CameraManager` は同時に一つの一時視点を管理します。通常カメラの選択を保持し、その間は `CameraComponent::OnUpdate` による追従を止めます。復帰には開始時のビュー行列を使用するため、通常カメラの `OnActivated` は呼ばれません。

1. `auto id = cameras.BeginTemporaryView(eye, target, 0.6f);` で開始します。既に使用中なら 0 を返すため、演出を開始せずに戻ります。
2. 演出側で毎フレーム `cameras.UpdateTemporaryView(id, dt)` を一度呼びます。移動中は `Moving`、到着後は `Holding` です。ポーズ中も更新される呼び出し元を使います。
3. `cameras.ReturnTemporaryView(id, seconds)` で現在の位置から復帰を開始します。復帰中は `Returning`、完了した更新で一度だけ `Restored` が返ります。0 秒を指定すると次の更新で復帰します。
4. シーン破棄時は `cameras.CancelTemporaryView(id)` で即時に元のビューを適用します。中断後と期限切れの ID では更新結果が `Inactive` になります。
5. 構図を保ったまま次の演出へ渡す場合は `cameras.ReleaseTemporaryView(id)` を使います。古い ID は無視されます。通常カメラは次の更新から出力を再開します。

カメラの進み具合は `TemporaryViewWeight(id)` で取得できます。OniTaiji の師匠との会話では、早送りしたときに振り向きとカメラの復帰時間を揃えるために使います。

## カメラの種類

| API | 挙動 |
|---|---|
| `FixedCameraComponent::LookAt(eye, target)` | 視点と注視点をワールド座標で設定します。 |
| `FollowCameraComponent::SetDistance(horz, vert)` | 所有 Actor を追うカメラの水平距離と高さを設定します。 |
| `FollowCameraComponent::SnapToIdeal()` | 追従カメラを設定位置へ移します。壁判定を有効にして途中に壁があれば手前に止めます。 |
| `OrbitCameraComponent` | 入力に応じて対象の周りを回るカメラです。 |
| `SetWallCollisionEnabled(bool)` / `IsWallCollisionEnabled()` | 壁判定を個別に設定・取得します。Orbit は既定でオン、Follow はオフです。Orbit の地面補正は独立しています。 |
| `SetFreezeYInAir(enable)` | 追従・周回カメラで、所有 Actor が空中にいる間の高さ制御を有効にします。 |

水平面の Actor に `actor->CreateComponent<toy::CameraFloorComponent>(size)` を追加すると、Follow と Orbit の視点を Actor の高さ + 0.1 以上に保ちます。透視投影では、画面手前で水面が途切れないよう、近クリップ面の下端が平面より上に収まるまで視点を引き上げます。[CameraFloorComponent](../../../ToyLib/include/Camera/CameraFloorComponent.h) の範囲は Actor を中心とする一辺 `size` の正方形です。視点の XZ 座標が複数の面に含まれるときは最も高い面を使います。キャラクターの接地判定には影響しません。

Follow と Orbit は [壁の検出処理](../../../ToyLib/src/Camera/CameraCollision.cpp) を共有します。壁判定を有効にした Follow は本体からカメラ側にある `C_WALL` の手前まで視点を寄せ、遮蔽が解けるとスプリングで元の距離へ戻ります。本体より前方の注視点と本体の間にある壁は対象外です。Orbit は距離と遮蔽を補間し、地面との距離も補正します。

固定の構図には定点カメラを使えます。プレイヤーに付けるカメラでは追従か周回を選び、必要に応じて空中での高さ制御を調整します。

[FixedCameraComponent.h](../../../ToyLib/include/Camera/FixedCameraComponent.h) · [FollowCameraComponent.h](../../../ToyLib/include/Camera/FollowCameraComponent.h) · [OrbitCameraComponent.h](../../../ToyLib/include/Camera/OrbitCameraComponent.h) · [CameraAirYController.h](../../../ToyLib/include/Camera/CameraAirYController.h)

## 使用例

カメラ用 Actor を生成し、原点を見下ろす定点カメラに切り替えます。

```cpp
#include "ToyLib.h"

void UseFixedCamera(toy::Application& app)
{
    auto* actor = app.GetActorManager()->Create<toy::Actor>();
    auto* camera = actor->CreateComponent<toy::FixedCameraComponent>();
    camera->LookAt(Vector3(0.0f, 5.0f, -10.0f), Vector3::Zero);
    app.GetCameraManager()->Activate(camera->Handle());
}
```

移動する対象には毎フレーム更新前に `FollowTemporaryView(id, eye, target)` を呼びます。補間開始時の画角と進行度を維持し、到着後は即座に追従します。現在の画角から新しい補間を開始する場合は `RetargetTemporaryView` を使います。
