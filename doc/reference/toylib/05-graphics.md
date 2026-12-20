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
| `SkeletalMeshComponent::Animation()` | 再生するアニメーションを選択するか、再生状態を直接操作します。 |
| `WireframeComponent::SetLines(endpoints)` / `SetPolygonOutline(vertices)` | 線分の集合または多角形の輪郭を指定します。 |
| `UnlitMeshComponent::SetTriangles(vertices)` | ライティングを適用しない三角形の頂点を設定します。 |

`VisualComponent` の派生クラスを作る場合は `GatherRenderItems()` で描画項目をキューに登録できます。

[VisualComponent.h](../../../ToyLib/include/Graphics/VisualComponent.h) · [MeshComponent.h](../../../ToyLib/include/Graphics/Mesh/MeshComponent.h) · [SkeletalMeshComponent.h](../../../ToyLib/include/Graphics/Mesh/SkeletalMeshComponent.h) · [WireframeComponent.h](../../../ToyLib/include/Graphics/Mesh/WireframeComponent.h) · [UnlitMeshComponent.h](../../../ToyLib/include/Graphics/Mesh/UnlitMeshComponent.h)

## 画像とテキスト

| API | 挙動 |
|---|---|
| `SpriteComponent::SetTexture(texture)` / `SetScale(w, h)` | スプライトの画像とスケールを設定します。 |
| `TextSpriteComponent::SetFont(font)` / `SetText(text)` | 画面に表示する文字のフォントと内容を設定します。 |
| `NineSliceSpriteComponent::SetBorder(px)` / `SetSize(size)` | 端を分割する幅と、拡縮後のサイズを設定します。 |
| `BillboardComponent::SetFacing(facing)` / `GetFacing()` | 画像・文字の向きを `BillboardFacing` で指定・取得します。 |
| `BillboardComponent::SetShading(mode)` | 画像の既定は `Shading::Unlit` です。`Shading::SimpleLit` は環境光と上向きの法線に対する平行光の拡散色を画像に掛けます。点光源と影は使いません。 |
| `BillboardComponent::SetEnableFog(enabled)` | 画像にシーンの霧を適用します。既定は無効です。 |
| `BillboardComponent::SetAlphaMask(enabled)` | 有効にするとアルファ値 0.5 未満を破棄し、残りを不透明として深度を書き込みます。加算合成より優先します。既定は無効です。 |
| `TextBillboardComponent` | ビルボードでワールド空間に文字を表示します。 |
| `FootSpriteComponent` / `GroundConformSpriteComponent` | 足元に画像を置く、または地面の形状に合わせて表示します。 |

HUD の文字には `TextSpriteComponent`、Actor の頭上などに置く文字には `TextBillboardComponent` を使えます。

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
| `toy::kit::LoadParticle(app, id)` | KitGear/Particles から ID に対応する定義を読み込みます。 |
| `toy::kit::ParticleDefinition::Attach(actor)` | テクスチャと設定を適用し、再生を開始します。 |
| `ParticleComponent::Configure(desc)` | 設定を検証して停止状態にします。失敗時は false を返し、直前の状態を保持します。 |
| `Play()` / `Restart()` | 開始または一時停止から復帰します。Restart は初期配置からやり直します。 |
| `Pause()` / `Resume()` | 描画を維持したまま時間を止め、再開します。 |
| `Stop()` / `Clear()` | Stop は新規発生を止め、既存粒子の寿命まで更新します。Clear は即時に消します。 |
| `SceneCaptureComponent::Capture()` / `RenderSurfaceComponent` | シーンを描画先へキャプチャし、サーフェスで結果を表示できます。 |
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
#include "KitParticle/ParticleDefinition.h"

bool StartParticles(toy::Actor& actor, const std::string& id)
{
    return toy::kit::LoadParticle(*actor.GetApp(), id).Attach(actor) != nullptr;
}
```
