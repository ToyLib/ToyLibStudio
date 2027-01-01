# ToyLib と ToyKit の全体構成

[開発者向け目次](../README.md) · [1 フレームの処理順](frame.md) · [設計判断](../design/runtime.md) · [Desc・JSON・API の関係](desc-json-api.md)

ToyLib がフレームを進め、ゲーム側がその中で ToyKit を呼び出します。たとえば OniTaiji でタイトルからフィールドへの遷移を追うときは、[GameApp.cpp](../../../Game/OniTaiji/src/GameApp.cpp) のシーン登録から読み始めます。

## コードの依存関係

矢印は利用する側から利用される側へ向きます。図は主要な依存だけを示します。

```mermaid
flowchart TD
    G["ゲーム固有の GameApp・シーン"] --> K["ToyKit"]
    G --> L["ToyLib"]
    K --> L
    D["GearDebug"] --> K
    A["GearEditor"] --> K
    D --> U["GearUI"]
    A --> U
    U --> L
    U --> I["GearImGui"]
    K --> Lua["ToyKitLua"]
    T["StudioTools"] --> K
    T --> A
    TG["ToyGen 製ゲーム"] --> L
    K --- C["KitCore / KitWorld / KitGameplay など"]
    L --- E["Engine / UI / Physics / Render / Audio など"]
```

実行時には ToyLib の [Application](../../../ToyLib/src/Engine/Core/Application.cpp) がゲーム側の関数を呼びます。OniTaiji の GameApp は次のように ToyKit へ処理を渡します。

| GameApp での処理 | GameFlow での処理 |
|---|---|
| 起動時にシーン ID と型を登録 | `StartFlow` で GameFlow.json の初期シーンを開始 |
| `ProcessInput(input)` | `ProcessInput` で遷移状態に応じて入力を渡す |
| `UpdateGame(deltaTime)` | `Update` でシーンの進行やフェードを処理 |
| 終了時に `Shutdown()` を呼んでから GameFlow を解放 | 現在のシーンを終了 |

## ToyKit のファイル配置

公開ヘッダーは [include](../../../ToyKit/include/)、実装と内部ヘッダーは [src](../../../ToyKit/src/) に置き、両方で同じ機能分類を使います。ヘッダーだけで完結する機能には実装用のディレクトリは不要です。

| ディレクトリ | 担当する機能 |
|---|---|
| `KitCore` | アプリの起動、シーン遷移、プロジェクト設定、セーブ |
| `KitScene` | シーンの構築、配置、環境、音声、ステージ |
| `KitWorld` | 配置するオブジェクト、地形、ライト、パーティクル、エフェクト、シーンキャプチャ、Prefab |
| `KitCharacter` | キャラクター定義、行動グラフ、Action、操作、戦闘、モーション |
| `KitGameplay` | Agent、インタラクション、アイテム、仲間、飛翔物、出現、遭遇、クエスト、進捗 |
| `KitEvent` | イベントの定義、通知、トリガー |
| `KitScenario` | 会話、カットシーン、演出、フェーズ進行 |
| `KitUI` | HUD、メニュー、ウィジェット |
| `KitScript` | Lua の実行、スクリプトのキャッシュ |
| `KitStudio` | 制作ツール共通の素材管理、ディレクトリ設定、保存処理 |
| `KitTemplate` | ゲームテンプレート向けの共通処理 |

機能固有の `Desc`、`Json`、`Document`、`Runtime` はその機能にまとめます。例えば、アイテムの編集と保存は `KitGameplay/Item/ItemDocument.h`、行動定義の編集と保存は `KitCharacter/Behavior/BehaviorProject.h` が入口です。編集 UI とプレビューは ToyKitGear に置きます。

## 変更箇所を探す

| 調べたいこと | 最初に読む実装 | 次に確認すること |
|---|---|---|
| 遷移要求がいつ反映されるか | [GameFlow.cpp](../../../ToyKit/src/KitCore/Flow/GameFlow.cpp) | `RequestChange` と `Update` の状態分岐 |
| ステージの配置が決まる場所 | [IScene_Layout.cpp](../../../ToyKit/src/KitScene/IScene_Layout.cpp) | [SceneDefinitionResolver](../../../ToyKit/src/KitScene/SceneDefinitionResolver.cpp) と [シーン構成](../../toykit/architecture.md) |
| キャラクターの行動 | [CharacterRuntime.cpp](../../../ToyKit/src/KitCharacter/CharacterRuntime.cpp) | 状態遷移と Action の実行。単一行動は [KitGameplay/Agent](../../reference/toykit/03-kit-behavior.md) |
| 飛翔体と弾幕 | [KitGameplay/Projectile](../../reference/toykit/02-kit-prefab.md) | [Projectile Designer](../../../ToyKitGear/Apps/ProjectileDesigner/README.md) での編集と軌道確認 |
| メニュー裏で操作できる理由 | [UIStack.cpp](../../../ToyLib/src/UI/UIStack.cpp) | [ActorManager.cpp](../../../ToyLib/src/Engine/Core/ActorManager.cpp) の入力と更新の条件 |
| 衝突したフレームの位置 | [PhysWorld_Collision.cpp](../../../ToyLib/src/Physics/PhysWorld_Collision.cpp) | `Test` と Actor 更新の前後関係 |
| 画面外の物体が落とす影 | [FrameQueueBuilder.cpp](../../../ToyLib/src/Render/FrameQueueBuilder.cpp) | 影の収集と通常描画のカリング順 |

各モジュールの公開 API は [ToyLib](../../reference/toylib/README.md) と [ToyKit](../../reference/toykit/README.md) にまとまっています。

## CMake のビルド単位

ゲーム選択を含むアプリの有無は `TOY_BUILD_GAMEAPP` で、Designer 群の有無は `TOY_BUILD_STUDIO` で指定します。後者だけを OFF にするとランチャーとゲーム内の編集機能は残ります。Kit 単体と GearDebug をそれぞれ検証するには、別々のビルドディレクトリを使います。

```sh
cmake -S . -B build/kit -DTOY_BUILD_GAMEAPP=OFF -DBUILD_TESTING=ON
cmake --build build/kit
ctest --test-dir build/kit --output-on-failure

cmake -S . -B build/debug-ui -DTOY_BUILD_GAMEAPP=OFF -DTOY_BUILD_GEAR_DEBUG=ON -DBUILD_TESTING=ON
cmake --build build/debug-ui
ctest --test-dir build/debug-ui --output-on-failure
cmake --build build/debug-ui --target GearDebugSmoke
```

[GearTargets.cmake](../../../cmake/GearTargets.cmake) は GameApp または GearDebug を有効にしたときだけ読み込みます。通常構成の GameApp は GearDebug と GearEditor をリンクし、起動時に作品ごとの登録を選びます。

`TOY_KIT_GAME=StarRelay` に絞ると、GameApp は共通モニター用の GearDebug と GearUI をリンクし、GearEditor を除外します。作品単体の StarRelayAppSmoke と StarRelaySmoke は GearUI や ImGui にも依存しません。

Xcode でも ToyKit、GearImGui、GearUI、GearDebug、GearEditor は別々の静的ライブラリです。

[ProjectTargets.cmake](../../../cmake/ProjectTargets.cmake) でゲームとツールを分けています。ランチャー登録は GameApp で一度だけコンパイルします。

| ターゲット | 内容 |
|---|---|
| ToyLib | Renderer と任意の追加描画、Application と任意の UI 拡張。ImGui に依存しない |
| GearImGui | Dear ImGui 本体と SDL3、SDL Renderer、OpenGL、Vulkan バックエンド |
| ToyKit | シーン・ゲーム内 UI・Lua などの実行機能。ToyLib と ToyKitLua を利用 |
| GearUI | ToyLib と GearImGui を使うパネル・入力・描画の共通処理 |
| GearDebug | GearUI と ToyKit を使うデバッグ表示 |
| GearEditor | GearUI と ToyKit を使うシーン選択・編集 |
| GameApp | Studio/Launcher、Studio/RegisterGame.cpp と main。制作ツール無効時も作品選択と `--game` を提供 |
| KitProjects | `Entry.h` に `// @project ToyKit` を指定した作品。ToyKit のみをリンクし、Studio の開発 UI を登録しない |
| GameProjects | 新規ゲームの既定。ToyKit と ToyGen を利用可能 |
| GeneratedProjects | ToyGen 専用の作品。ToyKit への依存を検出するため、`Entry.h` に `// @project ToyGen` を指定 |
| StudioDocuments | Character Designer と Scenario Designer のデータ処理 |
| StudioTools | Studio の画面とプレビュー。StudioDocuments と GearEditor を利用 |

[回帰テスト](../../../tests/CMakeLists.txt) は `-DBUILD_TESTING=ON` で有効になります。ToyLibTests は ToyLib、ToyKitTests と GameTests は ToyKit、StudioTests は StudioDocuments をリンクします。LauncherTests は画面選択をテスト用の関数に差し替え、作品選択と起動モードを検証します。通常のビルド後に `ctest --test-dir build --output-on-failure` で全分類を実行できます。GearDebugTests はカメラ表示、GearTests はシーン選択・HUD 編集・レイアウトを検証します。ToyKitTests のリンクに Gear や ImGui は含まれません。画面を使う GameplaySmoke、StarterSmoke、[OverlaySmoke](../roadmap/toykit-imgui-overlay.md) は個別にビルドして、実行ファイルのあるディレクトリで起動します。
