# ライブラリ開発者向け資料

[ドキュメント総合目次](../README.md)

ゲームの作り方は [RAW](../toylib/README.md) または [ToyKit Gear](../toykit/README.md) を参照してください。ここではライブラリを変更する人のために、当時の前提と検証記録を残しています。

## 変更箇所から調べる

独立アプリ用の [CMake テンプレート](cmake_templates) は開発用の参考資料です。Studio の通常ビルドにはリポジトリ直下の CMakeLists.txt を使います。

- 公開面を変える前に [API の整理方針](roadmap/public-api-cleanup.md) と [マニュアル編集](manual.md) を確認。
- 毎フレームの動作は [Actor](roadmap/actor-component.md) → [入力](roadmap/input-system.md) → [物理](roadmap/physics-collision.md) → [カメラ](roadmap/camera-system.md) を参照。
- 見た目と音は [素材](roadmap/asset-manager.md)・[アニメーション](roadmap/animation-system.md)・[粒子](roadmap/particle-system.md)・[UI](roadmap/ui-system.md)・[音声](roadmap/audio-system.md) を参照。
- 描画順と同期は [Render Graph](roadmap/render-graph.md)・[リソース寿命](roadmap/gpu-resource-lifetime.md)・[転送](roadmap/gpu-resource-uploads.md)・[計測](roadmap/gpu-profiling.md) を参照。

[設計・計測記録の全目次](records.md) には検討中の案も含みます。利用可能な仕様は [現行 API](../reference/README.md) と宣言を確認してください。

## ToyLib と ToyKit の実装を追う

1. [全体構成と変更箇所の探し方](architecture/toylib-toykit.md)
2. [1 フレームの処理順とポーズ時の挙動](architecture/frame.md)
3. [シーン遷移・Actor 更新・影描画の設計判断](design/runtime.md)

## 構成と設計判断

- [ToyLib から Assimp 依存を取り除く計画](roadmap/remove-assimp.md)
- [Assimp 撤去後のメッシュとアニメーションの整理](roadmap/animation-cleanup.md)
- [ボーンに取り付けたメッシュの描画修正](roadmap/rigid-mesh-attachments.md)
- [ToyKit への ImGui 分離と追加描画の仕組み](roadmap/toykit-imgui-overlay.md)
- ToyLib の [Renderer リファクタリング記録（R1〜R7）](design/renderer-refactor.md)
- ToyKit の [設計ガイドライン](design/toykit.md) と [GameFlow のレビュー](design/gameflow-review.md)
- ToyGen の [構成と責務](architecture/toygen.md) と [設計判断](design/toygen.md)

## GPU 計算と性能計測

- [Vulkan Push Descriptors 移行計画](roadmap/push-descriptors.md)
- [macOS の Vulkan 専用化と Windows・Linux の OpenGL 4.5 移行案](roadmap/render-backends.md)
- [ToyGen の GPU 計算と描画の開発計画](roadmap/gpu-programming.md)
- [FirstLight の GL・VK 性能比較と macOS の描画先取得待ち](roadmap/firstlight-performance.md)
- [First Light での SPIR-V 1.0 と 1.6 の比較](roadmap/firstlight-spirv.md)

## ゲーム開発計画

- [鬼退治 — 犬丸・翡翠・猿吉から鬼ヶ島まで](roadmap/onitaiji.md)

## 検討中の変更

- [大型の敵の部位別コライダー（先行）](roadmap/boss-colliders.md)
- [ToyKit Gear アプリのリファクタリング計画](roadmap/gear-apps-refactoring.md)
- [Object Designer で組み立てる複合オブジェクト（Prefab）](roadmap/object-prefabs.md)
- [Billboard の照明対応と TextBillboard の互換性](roadmap/billboard.md)
- [OniTaiji から ToyKit へ共通機能を移す計画](roadmap/onitaiji-reuse.md)
- [Star Relay から考える ToyKit 標準アセットと Studio 連携](roadmap/star-relay-reuse.md)
- [会話演出から ToyLib へ移す機能と検証手順](roadmap/cutscene.md)

[攻撃処理の草案](design/combat-draft.md) · [ToyKit の機能候補](roadmap/toykit.md) · [保留中の改善項目](roadmap/todo.md)

実装済みの機能は [API リファレンス](../reference/README.md) で確認してください。
