# 第6章 Render

[機能目次](README.md) · [宣言索引](headers.md) · [RAW 教材](../../toylib/README.md)

レンダラーはカメラ、照明、描画項目をまとめてフレームを描画します。ゲーム側は `IRenderer` を通じて共通の描画設定を操作できます。

### OpenGL との直接連携

GL 固有のコードは `#if TOY_ENABLE_OPENGL` で囲み、必要に応じて `Render/GL/GLShader.h` や `Render/GL/GLTextureGPU.h` を直接インクルードします。
`toy::GLTextureGPU::NativeID(texture)` は OpenGL のテクスチャ名を返します。未生成時と Vulkan 使用時は 0 です。テクスチャの所有権は ToyLib に残ります。

## フレームの実行順

`IRenderer::Draw` は GL・VK 共通の内部 Render Graph で、そのフレームに必要な描画先とパスの順序を決めます。Capture はメインの影更新前に実行します。ポスト処理の対象は OverlayScreen までで、UI、Fade、外部 Overlay は最後に画面へ合成します。stage1 だけを指定した場合は SceneRT から直接画面へ出力します。

開発時は環境変数 `TOY_DUMP_RENDER_GRAPH=1` で毎フレームの画像の用途と依存関係をログに出力できます。[実装とパス追加の手引き](../../development/roadmap/render-graph.md#パスの追加と検証)も参照してください。

## フレームの設定

| API | 挙動 |
|---|---|
| `Application::GetRenderer()` | 現在使用しているレンダラーを取得します。 |
| `IRenderer::SetClearColor(color)` | フレームのクリア色を設定します。 |
| `SetVSync(enabled)` / `IsVSyncEnabled()` | 垂直同期の設定を変更・取得します。 |
| `SetShadowEnabled(enabled)` / `IsShadowEnabled()` | レンダラー全体の影の有効状態を変更・取得します。 |
| `GetRenderStats()` | フレーム単位の描画回数、キュー項目数、キャプチャ回数を取得します。シャドウ描画回数はメイン描画回数に含まれます。 |
| `WorldToScreen(worldPos)` | ワールド座標を画面座標へ投影し、`ScreenProjectResult` を返します。 |
| `GetLightingManager()` | シーンのライティング設定を扱うマネージャーを取得します。 |
| `LightingManager::SetDirectionalLight(light)` / `SetFogInfo(fog)` | 平行光源やフォグを更新します。 |
| `SetPostEffect(desc)` / `GetPostEffect()` | 最大2段のポストエフェクトを設定・取得します。 |

ポストエフェクトは `PostEffectDesc::stage0` と `stage1` に種類と強さを指定します。各ステージの既定の種類は `None` です。

[IRenderer.h](../../../ToyLib/include/Render/IRenderer.h) · [LightingManager.h](../../../ToyLib/include/Render/LightingManager.h) · [PostEffect.h](../../../ToyLib/include/Render/PostEffect.h)

## 描画キューと描画先

| API | 挙動 |
|---|---|
| `RenderItem` / `RenderQueue::Push(item)` | 描画データを組み立て、キューへ登録します。 |
| `IRenderer::GetDrawPipeline(item)` | 種類・パス・合成・深度・カリングを決めてから呼び、戻り値を `item.pipeline` に設定します。描画条件を変更した場合は再取得します。GL で独自のプログラムを使う場合だけ第2引数に登録名を渡します。 |
| `RenderQueue::Clear()` | キューをクリアします。描画順は FrameQueueBuilder がパス別のインデックスを並べ替えて管理します。 |
| `RenderItemPayloads.h` | スプライト、メッシュ、パーティクルなどの項目ごとに追加データを定義します。 |
| `UploadPolyline(points, closed)` | 2点以上の折れ線を転送します。返されたジオメトリはフレーム内でのみ使用します。 |
| `RequestSceneCapture(request)` | 次の `Draw()` でメイン描画の前にキャプチャを実行します。 |
| `DrawToRenderTarget(request)` / `IRenderTarget::Resize(w, h)` | 指定した描画先への描画と、描画先の寸法変更を扱います。 |

OpenGL と Vulkan のシーンキャプチャは[共通の描画順](../../../ToyLib/src/Render/BucketTraversal.h)を使います。`drawSky` で空、`drawWorld` で不透明物、前段のエフェクト、透明物、後段のエフェクトを順に描画します。UI やキャプチャ画像を使う水面などの `Surface` は除外します。

描画項目を生成する入口は `VisualComponent::GatherRenderItems()` です。OpenGL と Vulkan の実装や固有のリソース型は各バックエンドのヘッダにあります。

描画時は [FrameQueueBuilder](../../../ToyLib/src/Render/FrameQueueBuilder.h) が視点ごとに描画項目を収集し、カリングと分類を行います。[FrameQueue](../../../ToyLib/include/Render/FrameQueue.h) 内の項目は登録順のまま、各バケットのインデックスを並べ替えます。シャドウのソートキーは各レンダラーが提供します。

[RenderQueue.h](../../../ToyLib/include/Render/RenderQueue.h) · [RenderItem.h](../../../ToyLib/include/Render/RenderItem.h) · [RenderItemPayloads.h](../../../ToyLib/include/Render/RenderItemPayloads.h) · [IRenderTarget.h](../../../ToyLib/include/Render/IRenderTarget.h) · [GLRenderer.h](../../../ToyLib/include/Render/GL/GLRenderer.h) · [VKRenderer.h](../../../ToyLib/include/Render/VK/VKRenderer.h)

## 描画パラメータ

Sprite、UnlitQuad、UnlitMesh、Debug、Surface、Particle は、描画用 Payload の `tint` と `opacity` を 1 個の `vec4` で渡します。RGB は乗算色、A は不透明度です。既定値は白と 1 です。色を変更しない場合も同じ値を渡します。

| 用途 | OpenGL uniform | Vulkan push constant | xyz | w |
|---|---|---|---|---|
| 色と不透明度 | `uTintOpacity` | `tintOpacity` | 乗算色 | 不透明度 |
| フェード | `uColorOpacity` | `colorOpacity` | 表示色 | 不透明度 |
| 粒子の横軸 | `uCameraRightSize` | `cameraRightSize` | カメラ右方向 | 粒のサイズ |
| 粒子の縦軸 | `uCameraUpLifeMax` | `cameraUpLifeMax` | カメラ上方向 | 寿命上限（秒） |

粒子の描画では横軸、縦軸、色の順で 16 バイトずつ配置します。更新用の Compute Shader と Transform Feedback のパラメータは別です。

旧コードから移行する場合は SpritePayload と DebugPayload の `color` を `tint` に、両者と UnlitQuadPayload の `alpha` を `opacity` に変更してください。UnlitQuadPayload の先頭の `useTint` は削除しました。独自の GL シェーダーも表の uniform に合わせ、VK は対応する SPIR-V を再生成してください。

## シェーダー一覧

Vulkan のシャドウマップ生成は頂点シェーダーと固定機能の深度テスト・書き込みで行います。色出力のあるパイプラインにはフラグメントシェーダーが必要です。メッシュのライティングでは平行光の近景・遠景を切り替え、境界のブレンド区間だけ両方の影マップに 3×3 PCF を適用します。

用途ごとに OpenGL と Vulkan の GLSL ソースを対応づけています。`.vert` は頂点、`.frag` はフラグメント、`.comp` はコンピュートシェーダーです。

| 用途 | OpenGL | Vulkan |
|---|---|---|
| 静的メッシュのライティング | [`StaticMesh.vert`](../../../ToyLib/Shaders/GL/StaticMesh.vert) · [`MeshPhong.frag`](../../../ToyLib/Shaders/GL/MeshPhong.frag) | [`Mesh.vert`](../../../ToyLib/Shaders/VK/src/Mesh.vert) · [`MeshPhong.frag`](../../../ToyLib/Shaders/VK/src/MeshPhong.frag) |
| スキン付きメッシュのライティング | [`SkinnedMesh.vert`](../../../ToyLib/Shaders/GL/SkinnedMesh.vert) · [`MeshPhong.frag`](../../../ToyLib/Shaders/GL/MeshPhong.frag) | [`SkinnedMesh.vert`](../../../ToyLib/Shaders/VK/src/SkinnedMesh.vert) · [`MeshPhong.frag`](../../../ToyLib/Shaders/VK/src/MeshPhong.frag) |
| 静的メッシュのシャドウマップ | [`ShadowMapping_Mesh.vert`](../../../ToyLib/Shaders/GL/ShadowMapping_Mesh.vert) · [`ShadowMapping.frag`](../../../ToyLib/Shaders/GL/ShadowMapping.frag) | [`Shadow_Mesh.vert`](../../../ToyLib/Shaders/VK/src/Shadow_Mesh.vert)（深度のみ） |
| スキン付きメッシュのシャドウマップ | [`ShadowMapping_Skinned.vert`](../../../ToyLib/Shaders/GL/ShadowMapping_Skinned.vert) · [`ShadowMapping.frag`](../../../ToyLib/Shaders/GL/ShadowMapping.frag) | [`Shadow_SkinnedMesh.vert`](../../../ToyLib/Shaders/VK/src/Shadow_SkinnedMesh.vert)（深度のみ） |
| 2D スプライト・UI | [`Sprite.vert`](../../../ToyLib/Shaders/GL/Sprite.vert) · [`Sprite.frag`](../../../ToyLib/Shaders/GL/Sprite.frag) | [`Sprite.vert`](../../../ToyLib/Shaders/VK/src/Sprite.vert) · [`Sprite.frag`](../../../ToyLib/Shaders/VK/src/Sprite.frag) |
| 照明を使わない四角形 | [`UnlitQuad.vert`](../../../ToyLib/Shaders/GL/UnlitQuad.vert) · [`UnlitQuad.frag`](../../../ToyLib/Shaders/GL/UnlitQuad.frag) | [`UnlitQuad.vert`](../../../ToyLib/Shaders/VK/src/UnlitQuad.vert) · [`UnlitQuad.frag`](../../../ToyLib/Shaders/VK/src/UnlitQuad.frag) |
| 照明を使わない線・ワイヤーフレーム | [`UnlitWire.vert`](../../../ToyLib/Shaders/GL/UnlitWire.vert) · [`UnlitWire.frag`](../../../ToyLib/Shaders/GL/UnlitWire.frag) | [`UnlitWire.vert`](../../../ToyLib/Shaders/VK/src/UnlitWire.vert) · [`UnlitWire.frag`](../../../ToyLib/Shaders/VK/src/UnlitWire.frag) |
| パーティクルの描画 | [`Particle.vert`](../../../ToyLib/Shaders/GL/Particle.vert) · [`Particle.frag`](../../../ToyLib/Shaders/GL/Particle.frag) | [`Particle.vert`](../../../ToyLib/Shaders/VK/src/Particle.vert) · [`Particle.frag`](../../../ToyLib/Shaders/VK/src/Particle.frag) |
| GPU パーティクルの更新 | [`ParticleUpdate.vert`](../../../ToyLib/Shaders/GL/ParticleUpdate.vert) | [`ParticleUpdate.comp`](../../../ToyLib/Shaders/VK/src/ParticleUpdate.comp) |
| スカイドーム・天候ドーム | [`WeatherDome.vert`](../../../ToyLib/Shaders/GL/WeatherDome.vert) · [`WeatherDome.frag`](../../../ToyLib/Shaders/GL/WeatherDome.frag) | [`WeatherDome.vert`](../../../ToyLib/Shaders/VK/src/WeatherDome.vert) · [`WeatherDome.frag`](../../../ToyLib/Shaders/VK/src/WeatherDome.frag) |
| 画面上の天候オーバーレイ | [`WeatherScreen.vert`](../../../ToyLib/Shaders/GL/WeatherScreen.vert) · [`WeatherScreen.frag`](../../../ToyLib/Shaders/GL/WeatherScreen.frag) | [`WeatherScreen.vert`](../../../ToyLib/Shaders/VK/src/WeatherScreen.vert) · [`WeatherScreen.frag`](../../../ToyLib/Shaders/VK/src/WeatherScreen.frag) |
| 雨・霧の個別オーバーレイ（ソースのみ） | [`RainFront.frag`](../../../ToyLib/Shaders/GL/RainFront.frag) · [`FogFront.frag`](../../../ToyLib/Shaders/GL/FogFront.frag) | — |
| 別の描画先のテクスチャをサーフェスに表示 | [`RenderSurface.vert`](../../../ToyLib/Shaders/GL/RenderSurface.vert) · [`RenderSurface.frag`](../../../ToyLib/Shaders/GL/RenderSurface.frag) | [`RenderSurface.vert`](../../../ToyLib/Shaders/VK/src/RenderSurface.vert) · [`RenderSurface.frag`](../../../ToyLib/Shaders/VK/src/RenderSurface.frag) |
| 画面全体のポストエフェクト | [`PostEffect.vert`](../../../ToyLib/Shaders/GL/PostEffect.vert) · [`PostEffect.frag`](../../../ToyLib/Shaders/GL/PostEffect.frag) | [`PostEffect.vert`](../../../ToyLib/Shaders/VK/src/PostEffect.vert) · [`PostEffect.frag`](../../../ToyLib/Shaders/VK/src/PostEffect.frag) |
| 画面フェード | [`PostEffect.vert`](../../../ToyLib/Shaders/GL/PostEffect.vert) · [`Fade.frag`](../../../ToyLib/Shaders/GL/Fade.frag) | [`Fade.vert`](../../../ToyLib/Shaders/VK/src/Fade.vert) · [`Fade.frag`](../../../ToyLib/Shaders/VK/src/Fade.frag) |

OpenGL は実行時に [GL の GLSL ソース](../../../ToyLib/Shaders/GL)を読み込み、コンパイルします。Vulkan は CMake の `VulkanShaders` ターゲットで [VK の GLSL ソース](../../../ToyLib/Shaders/VK/src)を `glslc` でコンパイルし、`VK/spv/` に生成した SPIR-V を実行時に読み込みます。通常の `PrepareRun` ビルドで実行先に反映されます。

GPU パーティクルの状態更新は、OpenGL では頂点シェーダーと Transform Feedback、Vulkan ではコンピュートシェーダーで行います。OpenGL の `RainFront.frag` と `FogFront.frag` はリポジトリに含まれ、現行のレンダラーは雨・霧のオーバーレイに `WeatherScreen.frag` を使います。

[OpenGL のシェーダー読み込み](../../../ToyLib/src/Render/GL/GLRenderer_Shader.cpp) · [Vulkan のパイプライン定義](../../../ToyLib/src/Render/VK/Pipeline/VKPipelinePresets.cpp) · [ポストエフェクト利用ガイド](../../toykit/post-effects.md)

## 使用例

フレーム全体にグレースケールを適用します。

```cpp
#include "ToyLib.h"

void EnableGrayscale(toy::Application& app)
{
    toy::PostEffectDesc effect;
    effect.stage0.type = toy::PostEffectType::Grayscale;
    app.GetRenderer()->SetPostEffect(effect);
}
```

## Vulkan の Shader Reflection

CMake と Xcode の Debug では、パイプライン作成時に読み込んだ SPIR-V の main を検査します。エラーになるとそのパイプラインの作成は失敗します。Release の通常ビルドと OpenGL は対象外です。

新しい組み込みシェーダーを追加するときは [プリセット](../../../ToyLib/src/Render/VK/Pipeline/VKPipelinePresets.cpp) と [テストの一覧](../../../tests/ToyLib/ShaderReflectionTests.cpp) に登録してください。新しいバッファ型には [ShaderValidation.cpp](../../../ToyLib/src/Render/VK/Pipeline/ShaderValidation.cpp) にメンバーの位置とサイズ、配列と行列の stride を追加します。Scene の格納方向も確認します。作品の Compute は選択済みのバイナリをテストで解析し、実行時にアプリが渡す binding 数と定数サイズを照合します。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build --target ShaderReflectionTests
ctest --test-dir build -R 'Shader(Reflection|Selection)Tests' --output-on-failure
```

`TOY_DUMP_SHADER_REFLECTION=1` を環境変数に指定すると、ステージ、各 binding、メンバーの offset とサイズ、頂点形式が出力されます。Xcode では Scheme の Run → Arguments で指定できます。

`[ShaderReflection] PointStep.comp.spv compute local size axis 0 shader=64 host=32` は、Compute の X 方向のローカルサイズが実行側の想定と違う場合の例です。Debug の build ディレクトリで `TOY_TEST_BAD_LOCAL_SIZE=1 ./PointComputeSmoke VK` を実行すると再現できます。型と形式の数値は VkDescriptorType と VkFormat です。

[検査範囲と依存更新](../../development/roadmap/shader-reflection.md)
