# ToyLib API リファレンス

[目的別ガイド](../../README.md)

ToyLib は C++20 のゲームライブラリです。このリファレンスでは、ゲームの起動、Actor と Component の構成、描画、物理、音声、UI など、ToyLib の API を機能ごとに扱います。

ゲーム側では通常、統合ヘッダ [`ToyLib.h`](../../../ToyLib/include/ToyLib.h) をインクルードします。主な名前空間は `toy` です。下の表から各章に対応するヘッダを参照できます。章名から、主な API の説明と C++ の使用例を参照できます。

[公開 API 一覧](#公開-api-一覧)では、型名や関数名から宣言元のヘッダーを探せます。

## 例の読み方

`#include` から始まる C++ 例は関数または型の定義としてビルドします。その他は呼び出し元のメンバーや変数を使う抜粋です。単体で起動するには [Catch Bar の完成コード](../../toylib/CatchBar/Entry.h) を使います。

## 章立て

| 章 | 内容 | ヘッダ |
|---|---|---|
| [1. Engine Core](01-engine-core.md) | アプリケーションの起動、Actor、Component | [Engine/Core](../../../ToyLib/include/Engine/Core) |
| [2. Engine Runtime](02-engine-runtime.md) | 入力、アニメーション再生、昼夜サイクル、単一起動 | [Input](../../../ToyLib/include/Input) · [Animation](../../../ToyLib/include/Animation) · [Environment](../../../ToyLib/include/Environment) · [Engine/Runtime](../../../ToyLib/include/Engine/Runtime) |
| [3. Asset](03-asset.md) | アセット管理、メッシュ、マテリアル、テクスチャ、アニメーション、音源、フォント | [Asset](../../../ToyLib/include/Asset) |
| [4. Camera](04-camera.md) | カメラ管理、追従・旋回・定点カメラ | [Camera](../../../ToyLib/include/Camera) |
| [5. Graphics](05-graphics.md) | メッシュ、スプライト、ビルボード、パーティクル、ライトなどの描画コンポーネント | [Graphics](../../../ToyLib/include/Graphics) |
| [6. Render](06-render.md) | レンダラー、描画キュー、描画先、ライティング、ポストエフェクト、OpenGL・Vulkan バックエンド | [Render](../../../ToyLib/include/Render) |
| [7. Environment](07-environment.md) | 空、天候、積雪 | [Environment](../../../ToyLib/include/Environment) |
| [8. Movement](08-movement.md) | 方向移動、FPS 移動、追従、慣性、周回 | [Movement](../../../ToyLib/include/Movement) |
| [9. Physics](09-physics.md) | 衝突判定、重力、センサー、物理ワールド | [Physics](../../../ToyLib/include/Physics) |
| [10. Audio](10-audio.md) | 効果音と BGM の再生、AudioSystem | [Audio](../../../ToyLib/include/Audio) |
| [11. UI](11-ui.md) | 画面管理、レイアウト、メッセージ、選択肢、確認ダイアログ | [UI](../../../ToyLib/include/UI) |
| [12. Developer Mode](12-engine-developer.md) | シーン編集、デバッグ描画、統計 | [Engine/Developer](../../../ToyLib/include/Engine/Developer) |
| [13. Utils](13-utils.md) | 数学、イージング、視錐台、JSON、文字列操作 | [Utils](../../../ToyLib/include/Utils) |

## 公開 API 一覧

[型名とヘッダーの索引](headers.md) を検索します。宣言元の場所と `ToyLib.h` から直接読み込まれるかを確認できます。

| 目的 | 入口 | 使い分け |
|---|---|---|
| 基本 | [Application・Actor](01-engine-core.md)、[入力](02-engine-runtime.md)、[素材](03-asset.md) | ゲームを起動して 1 フレームを組む |
| 基本 | [カメラ](04-camera.md)、[画像・モデル](05-graphics.md)、[UI](11-ui.md) | 見える結果を作る |
| 応用 | [環境](07-environment.md)、[移動](08-movement.md)、[物理](09-physics.md)、[音](10-audio.md) | Actor に機能を追加する |
| 拡張 | [Renderer](06-render.md)、[計測](12-engine-developer.md)、[数学](13-utils.md) | 表示や性能を検証する |
| 内部 | [開発資料](../../development/README.md) | GL・VK の実装を変更するときに読む |

通常の C++ 型は `toy`、数学の Vector3 や Matrix4 はグローバルです。[RAW](../../toylib/README.md)で使い、[ToyKit Gear](../../toykit/README.md)でも同じ基盤を利用します。

### ComputeProgramComponent

Vulkan の共有計算キューに複数の Dispatch を順に登録します。VKComputePipeline::CreateStorage は PointCompute と共通です。Reset は未記録ジョブをキャンセルし、古いバッファを遅延解放します。Output は PointCloud 用の弱参照を返すため、Reset 後は再接続が必要です。Download はキューを送信しフェンスで完了を待ちます。作品側の利用例は [ToyGen](../toygen/README.md) を参照してください。
