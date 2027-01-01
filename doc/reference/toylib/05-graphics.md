# 第5章 Graphics

[機能目次](README.md) · [宣言索引](headers.md) · [RAW 教材](../../toylib/README.md)

描画コンポーネントを Actor に取り付け、メッシュ、画像、文字、エフェクトを表示します。

## 共通設定とメッシュ

| API | 挙動 |
|---|---|
| `VisualComponent::SetVisible(visible)` | 表示の有無を設定します。 |
| `VisualComponent::SetLayer(layer)` / `SetDrawOrder(order)` | 描画レイヤーと描画順を指定します。 |
| `VisualComponent::SetTexture(texture)` / `GetTexture()` | FootSprite を含む派生クラスでテクスチャを共有します。 |
| `VertexArray::GetMaterialIndex()` / `SetMaterialIndex(index)` | Mesh が持つ材質配列の添字を取得・設定します。 |
| `MeshComponent::SetMesh(mesh)` | 描画するモデルを設定します。 |
| `SkeletalMeshComponent::SetOverrideColor(color)` | 本体を指定の単色で描きます。共有マテリアルや残像には影響しません。`std::nullopt` で解除します。 |
| `SkeletalMeshComponent::PlayTrail(seconds)` | 現在のモーションを変えずに指定秒数だけ残像を記録します。再指定すると時間を更新します。停止中は時間が進まず、記録終了後に残像が順に消えます。 |
| `SkeletalMeshComponent::IsTrailRecording()` | 時間指定または `AnimFlags::Trail` で記録が有効かを返します。 |
| `SkeletalMeshComponent::Animation()` | 再生するアニメーションを選択するか、再生状態を直接操作します。 |
| `WireframeComponent::SetLines(endpoints)` / `SetPolygonOutline(vertices)` | 線分の集合または多角形の輪郭を指定します。 |
| `UnlitMeshComponent::SetTriangles(vertices)` | ライティングを適用しない三角形の頂点を設定します。 |

`VisualComponent` の派生クラスを作る場合は `GatherRenderItems()` で描画項目をキューに登録できます。

[VisualComponent.h](../../../ToyLib/include/Graphics/VisualComponent.h) · [MeshComponent.h](../../../ToyLib/include/Graphics/Mesh/MeshComponent.h) · [SkeletalMeshComponent.h](../../../ToyLib/include/Graphics/Mesh/SkeletalMeshComponent.h) · [WireframeComponent.h](../../../ToyLib/include/Graphics/Mesh/WireframeComponent.h) · [UnlitMeshComponent.h](../../../ToyLib/include/Graphics/Mesh/UnlitMeshComponent.h)

## 基本図形

`ToyLib.h` をインクルードし、レンダラー初期化後に Actor に `PrimitiveComponent` を付けます。
図形の中心は Actor のローカル原点です。位置・回転・一様倍率は Actor で操作します。

```cpp
auto* actor = GetActorManager()->Create<toy::Actor>();
actor->SetPosition(Vector3{0, 1, 0});
auto* shape = actor->CreateComponent<toy::PrimitiveComponent>();
shape->SetSphere(1.0f);
shape->SetColor(Vector3{0.2f, 0.65f, 1.0f});
shape->SetDrawMode(toy::PrimitiveDrawMode::Lit);
shape->SetEnableShadow(true);
```

| 形状 | 寸法 |
|---|---|
| `SetCube(size)` / `SetBox(Vector3{x,y,z})` | 一辺の長さ、または各軸の全長 |
| `SetSphere(radius)` | 半径 |
| `SetCylinder(radius,height)` / `SetCone(radius,height)` | 底面の半径と Y 方向の全高 |
| `SetCapsule(radius,totalHeight)` | 半径と両端を含む全高。全高が直径と同じなら球 |
| `SetPlane(width,depth)` | XZ 平面の幅と奥行き。表は +Y |
| `SetDisk(radius)` / `SetRing(inner,outer)` | XZ 平面の円盤の半径、またはリングの内半径と外半径 |
| `SetGrid(width,depth,nx,nz)` | XZ 平面の幅・奥行きと各軸の区画数。線のみ |

円周の分割数は 3〜512（既定 32）、球・カプセルの半球ごとの分割数は 1〜256（既定 8）です。
グリッドは各軸 1〜512 区画です。形状の設定に失敗すると `false` を返し、元の形状が残ります。

- `Lit`（既定）は通常の静的メッシュと同じ照明を使います。シャドウマッピングが有効な場合、`SetEnableShadow` で影を落とすか選べます。
- `Unlit` は照明を適用せず両面を描きます。`Wire` は面の対角線を省き、輪郭と分割線を描きます。どちらも影を落としません。
- 同じ寸法・分割数の形状はアプリ内で頂点バッファを共有します。色とテクスチャは個別に変更できます。
  形状の交換時に GPU の完了を待つため、毎フレーム大きさを変える場合は Actor の `SetScale` を使います。
- 描画用のコンポーネントです。衝突判定には別途コライダーを付けます。

[PrimitiveComponent.h](../../../ToyLib/include/Graphics/Mesh/PrimitiveComponent.h) · [PrimitiveMesh.h](../../../ToyLib/include/Asset/Geometry/PrimitiveMesh.h) · [描画テストの例](../../../tests/Smoke/PrimitiveSmoke.cpp)

## 画像とテキスト

| API | 挙動 |
|---|---|
| `SpriteComponent::SetTexture(texture)` / `SetScale(w, h)` | スプライトの画像とスケールを設定します。 |
| `TextSpriteComponent::SetFont(font)` / `SetText(text)` | 画面に表示する文字のフォントと内容を設定します。 |
| `TextSpriteComponent::SetSoftShadow()` | メニュー、選択肢、会話本文、HUD ゲージの文字に共通の黒い影を付けます。右下に論理座標で各 1 ずらし、文字の不透明度の 45% で描きます。 |
| `TextSpriteComponent::SetShadow(offset, opacity)` | 黒い影を付けます。初期状態は無効です。`SetShadow(Vector2(2.0f, 2.0f))` で右下に論理座標で各 2 ずらし、文字の不透明度の 80% で描きます。第 2 引数に 0 を指定すると解除できます。 |
| `NineSliceSpriteComponent::SetBorder(px)` / `SetSize(size)` | 端を分割する幅と、拡縮後のサイズを設定します。 |
| `BillboardComponent::SetFacing(facing)` / `GetFacing()` | 画像・文字の向きを `BillboardFacing` で指定・取得します。 |
| `BillboardComponent::SetShading(mode)` | 画像の既定は `BillboardShading::Unlit` です。`BillboardShading::SimpleLit` は環境光と上向きの法線に対する平行光の拡散色を画像に掛けます。点光源と影は使いません。 |
| `BillboardComponent::SetEnableFog(enabled)` | 画像にシーンの霧を適用します。既定は無効です。 |
| `BillboardComponent::SetAlphaMask(enabled)` | 有効にするとアルファ値 0.5 未満を破棄し、残りを不透明として深度を書き込みます。加算合成より優先します。既定は無効です。 |
| `TextBillboardComponent` | ビルボードでワールド空間に文字を表示します。 |
| `FootSpriteComponent` / `GroundConformSpriteComponent` | 足元に画像を置く、または地面の形状に合わせて表示します。 |

HUD の文字には `TextSpriteComponent`、Actor の頭上などに置く文字には `TextBillboardComponent` を使えます。

`TextBillboardComponent::SetBlackOutline(true)` で文字に黒い縁取りを付けます。`IRenderer::CreateTextTexture(text, color, font, true)` でも同じ縁取りを指定できます。既定はオフです。縁の太さはフォントサイズに応じて変わり、26 ポイントでは文字テクスチャ上で 2 ピクセルです。共有フォントの設定は変わりません。

| BillboardFacing | 向き |
|---|---|
| `YAxis` | 画像の既定。木などを直立させたまま Y 軸周りにカメラを向けます。 |
| `CameraFacing` | 上下の傾きも含めてカメラの位置に正対します。 |
| `ScreenAligned` | 文字の既定。画面の端でも画面の水平・垂直に沿います。遠近による大きさの変化は維持します。 |

従来の文字の向きに戻すには `text->SetFacing(toy::BillboardFacing::YAxis)` を使います。`SetYawOnly(true)` は `YAxis`、従来描画に未反映だった `SetYawOnly(false)` は `CameraFacing` を選びます。`GetYawOnly()` は `YAxis` のときだけ true です。

画像の描画時に Actor の回転を上書きする処理を廃止したため、Collider は Actor に設定した向きを保ちます。

`TextBillboardComponent` は引き続き `BillboardComponent` から派生します。画像用の照明・霧・マスク設定は文字には作用しません。文字は両面をアルファ合成し、深度テストと距離フェードを使います。

[SpriteComponent.h](../../../ToyLib/include/Graphics/Sprite/SpriteComponent.h) · [TextSpriteComponent.h](../../../ToyLib/include/Graphics/Sprite/TextSpriteComponent.h) · [NineSliceSpriteComponent.h](../../../ToyLib/include/Graphics/Sprite/NineSliceSpriteComponent.h) · [FootSpriteComponent.h](../../../ToyLib/include/Graphics/Sprite/FootSpriteComponent.h) · [GroundConformSpriteComponent.h](../../../ToyLib/include/Graphics/Sprite/GroundConformSpriteComponent.h) · [BillboardComponent.h](../../../ToyLib/include/Graphics/Billboard/BillboardComponent.h) · [TextBillboardComponent.h](../../../ToyLib/include/Graphics/Billboard/TextBillboardComponent.h)

## エフェクトとライト

| API | 挙動 |
|---|---|
| `toy::kit::LoadParticle(paths, id)` | KitGear/Particles から ID に対応する定義を読み込みます。 |
| `toy::kit::AttachParticle(actor, definition)` | テクスチャと設定を適用し、再生を開始します。 |
| `ParticleComponent::Configure(desc)` | 設定を検証して停止状態にします。失敗時は false を返し、直前の状態を保持します。 |
| `Play()` / `Restart()` | 開始または一時停止から復帰します。Restart は初期配置からやり直します。 |
| `Pause()` / `Resume()` | 描画を維持したまま時間を止め、再開します。 |
| `Stop()` / `Clear()` | Stop は新規発生を止め、既存粒子の寿命まで更新します。Clear は即時に消します。 |
| `SceneCaptureComponent::Capture()` / `RenderSurfaceComponent` | シーンを描画先へキャプチャし、サーフェスで結果を表示できます。 |
| `PointLightComponent::SetLocalOffset(offset)` | Actor のローカル座標で光源位置を指定します。 |
| `SpotLightComponent::SetLocalDirection(direction)` / `SetConeAngles(inner, outer)` | 初期方向はローカル +Z。内外の半角は度で指定します。点光源と合わせてカメラごとに16灯まで描画します。登録数に上限はありません。 |
| `SpotLightComponent::SetCastShadow(true)` | メイン視点のスポットライトに影を付けます。既定はオフ。レンダラーの影が有効なとき、選別済みのライトのうち影を指定した上位2灯に、各1024×1024の深度マップを使います。 |
| `PointLightComponent::SetColor(color)` / `SetIntensity(intensity)` / `SetRadius(radius)` | 点光源の色、強度、半径を設定します。 |

### C++ で煙を出す

```cpp
auto* smoke = actor.CreateComponent<toy::ParticleComponent>();
smoke->SetTexture(texture);
auto desc = toy::ParticlePreset::Smoke();
desc.emission.duration = 2.f;
desc.particle.lifetime = 1.f;
if (smoke->Configure(desc)) smoke->Play();
```

この例では2秒放出し、さらに最大1秒更新します。Actor はその間残してください。
`duration` が 0 の場合は手動で停止するまで放出します。
プリセットは Spark、Water、Smoke、SnowField です。設定は emission（放出）、particle（個々の粒子）、motion（運動）、field（領域・追従）、render（描画）に分かれます。
`Emitter().State()` で再生状態を取得できます。F4 の Particle タブでは更新方式、経過時間、粒子の上限とバッファ容量を確認できます。GPU 上の生存数は読み戻しません。

シーンキャプチャの描画先やレンダラー設定については [Render](06-render.md) を参照してください。

[ParticleComponent.h](../../../ToyLib/include/Graphics/Effect/ParticleComponent.h) · [ParticleDesc.h](../../../ToyLib/include/Graphics/Effect/ParticleDesc.h) · [SceneCaptureComponent.h](../../../ToyLib/include/Graphics/Effect/SceneCaptureComponent.h) · [RenderSurfaceComponent.h](../../../ToyLib/include/Graphics/Effect/RenderSurfaceComponent.h) · [PointLightComponent.h](../../../ToyLib/include/Graphics/Light/PointLightComponent.h)

## 使用例

[Particle Designer](../../toykit/designers/particle.md) で保存した定義を ID で指定します。例えば `Explosion` は `KitGear/Particles/Explosion.json` に対応します。

```cpp
#include "ToyLib.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "KitWorld/Particle/ParticleJson.h"
#include "KitWorld/Particle/ParticleRuntime.h"

bool StartParticles(toy::Actor& actor, const std::string& id)
{
    const toy::kit::DefinitionPaths paths(*actor.GetApp()->GetAssetManager());
    const auto definition = toy::kit::LoadParticle(paths, id);
    return toy::kit::AttachParticle(actor, definition) != nullptr;
}
```
