# ImGui を ToyKit に移した結果

P1〜P4 実装済み。基点は `main` の `7f401cb8`、作業ブランチは `codex/toykit-imgui-overlay`。利用方法は [開発機能リファレンス](../../reference/toylib/12-engine-developer.md) を参照。

## 維持する動作

- ToyLib と ToyGen の単体利用では ImGui のヘッダー、実装、リンクが不要になる。ToyLib から ToyKit への依存を作らない。
- 既存の GameApp はゲーム画面への重ね描きと別ウィンドウ表示の両方を維持する。別ウィンドウの初期化に失敗した場合も画面内で編集できる。
- ランチャー、設定、各 Designer、ゲームの直接起動、ランチャーへの復帰を維持する。ゲームの C++ コードに ImGui の初期化を追加しない。
- F3 は開発者モード、F9 と F10 はさらに Studio 管理中のゲームに限定する。F9 は Scene Selector、環境編集は F10 → Environment。F8 の音量調整は現在どおり開発者モードに依存させない。

今回の対象は依存関係の整理。StudioApp の新設、任意の描画パスへの挿入、複数オーバーレイの管理は含めない。

## 依存関係と所有権

| 所属 | 担当 |
|---|---|
| ToyLib | Application と SDL イベントループ、入力、ゲーム UI、DebugStats、DebugDraw、GL/Vulkan のフレーム管理、任意の追加描画呼び出し |
| ToyKit | アプリに取り付ける UI 実装、ImGuiSystem、DebugMonitor、EditorUI、IME、音量パネル、ランチャーと設定画面、ImGui 用 GL/Vulkan/SDL バックエンド |
| Studio | 各 Designer の画面と編集ロジック。既存の ImGui 呼び出しは ToyKit 側の UI 用ターゲットを通じてビルドする |
| GameApp | アプリ生成時に ToyKit の UI を取り付ける。ToyGen 製ゲームも GameApp 経由なら同じ機能を使える |

「ToyKit に閉じ込める」範囲は ImGui の配布、ビルド、初期化、描画、終了処理とする。Studio の画面を描くコードまで ToyKit に移す必要はない。ToyLib 単体のアプリは UI 実装なしでも起動でき、その場合に F3 と F8 のパネルは提供しない。

## 追加描画と移行手順

### P1 描画順

ゲーム画面の最終フェード後、画面を提示する前に、Renderer が任意の [IRenderOverlay](../../../ToyLib/include/Render/IRenderOverlay.h) の `Submit()` を呼ぶ。中間描画には呼び出さない。追加描画がない場合は従来どおり `Draw()` を使う。

### P2 アプリへの取り付け

[Application の UI 契約](../../../ToyLib/include/Engine/Core/IApplicationUI.h) はイベント処理から終了処理までをまとめる。当時は GameApplication とランチャー経由で自動的に UI が有効になった。現在は [Gear 分離計画](toykit-gear.md) に沿って起動側で機能を選択する。独自の Application に開発パネルが必要なら、Initialize 前に `toy::kit::gear::ImGuiSystem::Attach(app)` を呼ぶ。旧 GetImGuiSystem の呼び出しは `toy::kit::gear::ImGuiSystem::Get(app)` に置き換え、未装着なら nullptr を扱う。

ImGuiSystem と DebugMonitor は toy 名前空間のまま、ヘッダーを KitDeveloper 配下へ移した。ランチャーもこの段階で ToyKit に移し、ToyLib から UI 実装への依存を解消した。

### P3 バックエンドとビルド

ImGui 本体は ToyKit/External/imgui に置く。CMake で imgui.h を直接使うターゲットは ToyKitImGui をリンクする。Renderer の ImGui 専用 API は廃止し、[ToyKit の描画実装](../../../ToyKitGear/src/GearUI/ImGuiRenderer.cpp) がバックエンドを管理する。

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
