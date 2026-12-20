# ImGui の移行記録と Gear の動作確認

ToyLib から ToyKit に ImGui を移した P1〜P4 の記録。以下の所属と利用方法は [Gear 分離後の構成](toykit-gear.md) に更新済み。基点は `main` の `7f401cb8`、作業ブランチは `codex/toykit-imgui-overlay`。利用方法は [開発機能リファレンス](../../reference/toylib/12-engine-developer.md) を参照。

## 維持する動作

- ToyLib、ToyGen、ToyKit の単体利用では ImGui のヘッダー、実装、リンクが不要になる。ToyLib から ToyKit への依存を作らない。
- 既存の GameApp はゲーム画面への重ね描きと別ウィンドウ表示の両方を維持する。別ウィンドウの初期化に失敗した場合も画面内で編集できる。
- ランチャー、設定、各 Designer、ゲームの直接起動、ランチャーへの復帰を維持する。ゲームの C++ コードに ImGui の初期化を追加しない。
- 開発者モードでは GearDebug 登録時に F3・F4、GearEditor 登録時に Studio 管理中のゲームで F9・F10 が使える。F9 は Scene Selector、環境編集は F10 → Environment。F8 の音量調整は現在どおり開発者モードに依存させない。

今回の対象は依存関係の整理。StudioApp の新設、任意の描画パスへの挿入、複数オーバーレイの管理は含めない。

## 依存関係と所有権

| 所属 | 担当 |
|---|---|
| ToyLib | Application と SDL イベントループ、入力、ゲーム UI、DebugStats、DebugDraw、GL/Vulkan のフレーム管理、任意の追加描画呼び出し |
| ToyKit | ゲーム進行とシーン遷移。GameFlow が編集側にも状態を通知する |
| GearImGui | Dear ImGui 本体と GL・Vulkan・SDL バックエンド |
| GearUI | ImGuiSystem、EditorUI、IME、音量パネル、描画と入力の管理 |
| GearDebug | DebugMonitor と計測表示 |
| GearEditor | SceneViewer とシーン選択・編集 |
| Studio | ランチャー、設定画面、各 Designer、起動時の Gear 構成の選択 |

## 追加描画と移行手順

### P1 描画順

ゲーム画面の最終フェード後、画面を提示する前に、Renderer が任意の [IRenderOverlay](../../../ToyLib/include/Render/IRenderOverlay.h) の `Submit()` を呼ぶ。中間描画には呼び出さない。追加描画がない場合は従来どおり `Draw()` を使う。

### P2 アプリへの取り付け

[Application の UI 契約](../../../ToyLib/include/Engine/Core/IApplicationUI.h) はイベント処理から終了処理までをまとめる。起動側が Initialize 前に機能を登録する。自作パネルには `toy::kit::gear::ImGuiSystem::Attach(app)`、F3・F4 には `toy::kit::gear::DebugMonitor::Attach(app)`、F9・F10 には `toy::kit::gear::SceneViewer::Attach(app, flow)` を使う。各機能は同じ ImGuiSystem を共有する。

### P3 バックエンドとビルド

ImGui 本体は `ToyKitGear/External/imgui/` に置き、[GearImGui](../../../cmake/GearTargets.cmake) としてビルドする。[GearUI の描画実装](../../../ToyKitGear/src/GearUI/ImGuiRenderer.cpp) がバックエンドを管理する。

Submit に共通の描画コンテキストを渡す代わりに、Vulkan では GetOverlayDevice と GetOverlayFrame から Renderer 所有のハンドルを借りる。デバイス情報の世代変更に追従し、フレームのコマンドバッファはその描画中だけ使う。

### P4 回帰確認

リポジトリのルートで次を実行する。

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build
cmake --build build --target OverlaySmoke GameplaySmoke StarterSmoke
ctest --test-dir build --output-on-failure
```

[OverlaySmoke](../../../tests/Smoke/OverlaySmoke.cpp) は実ウィンドウを使う。設定やシーンフォルダが作業中のゲームに影響しないよう、ビルド先の Game データをテスト用に複製し、ToyLib のリソースも参照できる状態にする。テスト用の Game/Settings/System/Application_Settings.json で `developerMode.enabled` を true にし、`developerMode.editorWindow` が false と true の両方で、テスト用ディレクトリから次を実行する。BUILD_DIR には build の絶対パスを指定する。

```sh
"$BUILD_DIR/OverlaySmoke" GL
"$BUILD_DIR/OverlaySmoke" VK
```

デバッグパネル、Scene Selector、Scene Editor を API で切り替え、F8 の SDL イベントを送り、リサイズと終了を確認する。Vulkan では再作成後の世代更新も確認する。実キー操作、IME、DPI 変更、最小化、全画面切り替え、別ウィンドウ初期化失敗時の画面内表示、設定の保存は別途手動で確認する。
