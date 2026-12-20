# ToyLib と ToyKit の全体構成

[開発者向け目次](../README.md) · [1 フレームの処理順](frame.md) · [設計判断](../design/runtime.md)

ToyLib がフレームを進め、ゲーム側がその中で ToyKit を呼び出します。たとえば OniTaiji でタイトルからフィールドへの遷移を追うときは、[GameApp.cpp](../../../Game/OniTaiji/src/GameApp.cpp) のシーン登録から読み始めます。

## コードの依存関係

矢印は利用する側から利用される側へ向きます。図は主要な依存だけを示します。

```mermaid
flowchart TD
    G["ゲーム固有の GameApp・シーン"] --> K["ToyKit"]
    G --> L["ToyLib"]
    K --> L
    K --> I["ToyKitImGui"]
    K --> Lua["ToyKitLua"]
    T["StudioTools"] --> K
    T --> I
    TG["ToyGen 製ゲーム"] --> L
    K --- C["KitCore / KitPrefab / KitBehavior など"]
    L --- E["Engine / UI / Physics / Render / Audio など"]
```

実行時には ToyLib の [Application](../../../ToyLib/src/Engine/Core/Application.cpp) がゲーム側の関数を呼びます。OniTaiji の GameApp は次のように ToyKit へ処理を渡します。

| GameApp での処理 | GameFlow での処理 |
|---|---|
| 起動時にシーン ID と型を登録 | `StartFlow` で GameFlow.json の初期シーンを開始 |
| `ProcessInput(input)` | `ProcessInput` で遷移状態に応じて入力を渡す |
| `UpdateGame(deltaTime)` | `Update` でシーンの進行やフェードを処理 |
| 終了時に `Shutdown()` を呼んでから GameFlow を解放 | 現在のシーンを終了 |

## 変更箇所を探す

| 調べたいこと | 最初に読む実装 | 次に確認すること |
|---|---|---|
| 遷移要求がいつ反映されるか | [GameFlow.cpp](../../../ToyKit/src/KitCore/GameFlow.cpp) | `RequestChange` と `Update` の状態分岐 |
| ステージの配置が決まる場所 | [IScene_Layout.cpp](../../../ToyKit/src/KitScene/IScene_Layout.cpp) | `ReadLayout` と [シーン構成](../../toykit/architecture.md) |
| キャラクターの行動 | [Prefab.cpp](../../../ToyKit/src/KitPrefab/Prefab.cpp) | [KitBehavior](../../reference/toykit/03-kit-behavior.md) の更新処理 |
| メニュー裏で操作できる理由 | [UIStack.cpp](../../../ToyLib/src/UI/UIStack.cpp) | [ActorManager.cpp](../../../ToyLib/src/Engine/Core/ActorManager.cpp) の入力と更新の条件 |
| 衝突したフレームの位置 | [PhysWorld_Collision.cpp](../../../ToyLib/src/Physics/PhysWorld_Collision.cpp) | `Test` と Actor 更新の前後関係 |
| 画面外の物体が落とす影 | [FrameQueueBuilder.cpp](../../../ToyLib/src/Render/FrameQueueBuilder.cpp) | 影の収集と通常描画のカリング順 |

各モジュールの公開 API は [ToyLib](../../reference/toylib/README.md) と [ToyKit](../../reference/toykit/README.md) にまとまっています。

## CMake のビルド単位

[ProjectTargets.cmake](../../../cmake/ProjectTargets.cmake) でゲームとツールを分けています。ランチャー登録は GameApp で一度だけコンパイルします。

| ターゲット | 内容 |
|---|---|
| ToyLib | Renderer と任意の追加描画、Application と任意の UI 拡張。ImGui に依存しない |
| ToyKitImGui | Dear ImGui 本体と SDL3、SDL Renderer、OpenGL、Vulkan バックエンド |
| ToyKit | ToyKitGear とゲーム機能。ToyKitImGui を内部で利用 |
| GameApp | Studio/Launcher、Studio/RegisterGame.cpp と main。制作ツール無効時も作品選択と `--game` を提供 |
| GameProjects | 新規ゲームの既定。ToyKit と ToyGen を利用可能 |
| GeneratedProjects | ToyGen 専用の作品。ToyKit への依存を検出するため、対象のフォルダ名を `generated_projects` で指定 |
| StudioDocuments | Character Designer と Scenario Designer のデータ処理 |
| StudioTools | Studio の画面とプレビュー。StudioDocuments と ToyKit を利用 |

[回帰テスト](../../../tests/CMakeLists.txt) は `-DBUILD_TESTING=ON` で有効になります。ToyLibTests は ToyLib、ToyKitTests と GameTests は ToyKit、StudioTests は StudioDocuments をリンクします。LauncherTests は画面選択をテスト用の関数に差し替え、作品選択と起動モードを検証します。通常のビルド後に `ctest --test-dir build --output-on-failure` で全分類を実行できます。ImGui を直接使用する ToyKitTests と StudioTests は ToyKitImGui にもリンクします。画面を使う GameplaySmoke、StarterSmoke、[OverlaySmoke](../roadmap/toykit-imgui-overlay.md) は個別にビルドして、実行ファイルのあるディレクトリで起動します。
