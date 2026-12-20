# ToyKit と ToyKit Gear の分離計画

設計案。以下のターゲットとビルド設定は移行後の提案であり、現行のコマンドではない。

## 目標

同じゲームを、Studio を起動せずに C++ からビルド・実行できるようにする。開発中は GearDebug だけを追加して F3・F4 を使えるようにし、配布時はゲームのソースを変えずに Gear と ImGui を外す。既存の Studio 利用者は従来どおりランチャーから制作・試遊できる。

| 構成 | 構成要素 | 起動と確認項目 |
|---|---|---|
| Kit 単体 | ToyKit | 直接起動。シーン遷移・入力・HUD・Lua を確認。F3・F4 の表示なし |
| Kit + GearDebug | ToyKit、ToyKitGearDebug | 直接起動。開発者モードで F3 の簡易表示・プロファイラーと F4 の詳細モニターを利用。F9・F10 や Designer は不要 |
| Studio | Studio のランチャー、ToyKit、GearDebug、編集ツール | ランチャーと直接起動を維持。開発者モードかつ管理対象のゲームで F9・F10 が使える |
| 配布 | ToyKit | 既存の Standalone を利用。開発者モードを拒否し、Gear と ImGui をリンクしない |

計測は引き続き ToyLib が担う。Kit 単体でも `GetCompletedFrameStats()` は利用できる。初回の分離では簡易 FPS 表示を二重実装しない。ToyLib RAW と ToyGen の単体利用にも新しい依存を追加しない。

## ランチャーは ToyLib Studio が所有する

ToyLib Studio は ToyLib RAW、ToyKit、ToyGen の作品と各 Designer をまとめて起動する統合アプリケーションとする。利用者の入口は従来のランチャーのまま維持する。

| 担当 | 責務 |
|---|---|
| Studio | 作品・ツールの登録と一覧表示、起動設定、描画バックエンドの選択、`--game` による直接起動、終了後のランチャー復帰 |
| ToyKit Gear | Studio や開発用 main から使える UI 基盤、デバッグ表示、編集機能を提供する |
| ゲーム側 | 単体起動にも Studio による起動にも使える Entry を提供する |

Studio が Gear の機能を選んで組み込む。ToyKit と Gear から Studio の登録一覧やランチャーを参照しない。GearLauncher ターゲットは作らない。

## 依存関係と配置

矢印はリンクする側から利用先を示す。Gear は製品群の名称とし、一括リンクを要求しない。

```text
ゲーム本体 → ToyKit → ToyLib
開発用 main → ゲーム本体 + ToyKitGearDebug
ToyLib Studio（ランチャー・作品登録・起動設定）
  → 登録したゲーム + GearUI + ToyKitGearDebug + ToyKitGearEditor + StudioTools

ToyKitGearDebug  → GearUI + ToyKit
ToyKitGearEditor → GearUI + ToyKit
GearUI           → ToyLib + ImGui
```

- **ToyKit** はゲームの実行、シーン遷移、プロジェクトの読み込み、Lua を担当する。公開ヘッダーも実装も Gear と ImGui を参照しない。
- **GearUI** は内部ターゲット。ImGui の初期化、描画、入力、IME、パネル登録を共用する。Debug と Editor が同時に有効でもゲーム側の UI を一度だけ取り付ける。Editor 専用の別ウィンドウ処理は依存を調べて分ける。
- **ToyKitGearDebug** は DebugMonitor、F3・F4、統計の表示と GPU 計測の操作を担当する。Editor、Launcher、StudioDocuments、Designer のいずれにも依存させない。
- **ToyKitGearEditor** は SceneViewer、Scene Selector、F9・F10、編集時の入力制御と再読み込みを担当する。既存の StudioTools と StudioDocuments は最初は維持する。
- **KitStudio** はファイルごとに判断する。StudioPaths のマウント・ID 検証や TerrainAsset など、ゲームも読むものは Kit に残す。AssetLaunch の起動要求は起動側で解釈し、必要な初期シーンなどを Kit に渡す。既存のファイル形式とプロジェクトパスを維持する。

新規の公開 API は `toy::kit::gear` を候補とする。実装内では `namespace gear = toy::kit::gear;` を使える。既存の `toy::ImGuiSystem` などの移動時は利用箇所を更新し、互換ヘッダーが必要なら Gear 側に置く。

## 開発者が選ぶ方法

現状の `TOY_BUILD_STUDIO` は主に制作ツールの有無を制御する。移行後はランチャーを含む Studio 全体を対象に広げ、新設する `TOY_BUILD_GEAR_DEBUG` は直接起動する開発用ゲームへの組み込みを制御する。Studio は自身に必要な GearDebug を明示的に要求する。設定ごとにビルドディレクトリを分ける。

| TOY_BUILD_STUDIO | TOY_BUILD_GEAR_DEBUG | 期待する結果 |
|---|---|---|
| OFF | OFF | Kit 単体。ImGui のソースやヘッダーがなくても構成・ビルドできる |
| OFF | ON | GearDebug 付き直接起動。ランチャー・作品一覧・Designer をビルドしない |
| ON | OFF | 既定案。Studio は従来の機能を持ち、直接起動の開発用ターゲットは Kit 単体 |
| ON | ON | Studio と直接起動の両方で GearDebug を利用できる |

配布ターゲットは全設定で Gear を含めない。ビルドで機能を選び、実行時の開発者モードで表示を許可する。両者を独立してテストする。

```cmake
# 提案。ゲーム本体は共通で、開発用の起動部だけが Gear を選択する。
target_link_libraries(MyGameDev PRIVATE MyGameProject ToyKit)
if(TOY_BUILD_GEAR_DEBUG)
    target_link_libraries(MyGameDev PRIVATE ToyKitGearDebug)
    target_compile_definitions(MyGameDev PRIVATE TOY_USE_GEAR_DEBUG=1)
endif()
```

開発用の起動部でアプリ構築後、`Initialize()` より前に明示的に Debug を取り付ける。リンク時の静的初期化には頼らない。開発者モードの判定は設定読み込み後に行う。ゲームの Entry やシーンに条件分岐を持ち込まない。

## 移行手順

先にディレクトリを分け、次に起動・表示・編集の依存を順に解消する。上記の依存図とビルド設定は Phase 5 完了時の構成を示す。

### Phase 1 — ディレクトリ分離と現行ビルドの維持

移動前に [既存の ImGui 移行記録](toykit-imgui-overlay.md) と現行テストを基に、起動・終了、F3・F4 の独立操作、F9・F10 の排他、編集終了とゲーム復帰の挙動を記録する。

| 現在 | 移動先 | 対象 |
|---|---|---|
| ToyKit の KitDeveloper | ToyKitGear の GearUI | ImGuiSystem、描画、IME などの共通処理 |
| ToyKit の KitDeveloper | ToyKitGear の GearDebug | DebugMonitor、プレビュー、計測表示 |
| ToyKit の KitEditor | ToyKitGear の GearEditor | SceneViewer、編集パネル |
| `ToyKit/External/imgui/` | `ToyKitGear/External/imgui/` | ImGui 本体とバックエンド |
| ToyKit の KitLauncher | `Studio/Launcher/` | ヘッダー、実装、起動設定、ウィンドウ管理 |
| `Game/RegisterGame.cpp` | `Studio/RegisterGame.cpp` | 作品登録の入口 |

- Gear は `ToyKitGear/include/` と `ToyKitGear/src/` の下に同名の機能別ディレクトリを置く。複数の責務を持つファイルはこの段階で分割しない。KitStudio、`tools/Studio/`、各ゲームの Entry は据え置く。
- ファイル移動と必要な参照修正だけを独立した変更にする。テストの相対 include、CMake のソース収集・除外、Xcode のファイル参照・検索パスを更新する。移動後も各ソースを従来と同じターゲットで一度だけコンパイルする。
- リンク関係、名前空間、API、動作は維持する。ToyKit から Gear への一時的な参照は Phase 3〜5 で解消する。

**完了条件**　既存の CMake・Xcode 構成でクリーンビルドし、移動前と同じテストと起動操作で差がないことを確認する。

### Phase 2 — Studio ランチャーの独立と直接起動の整備

- Studio が GameFactories.h の生成・登録と起動設定を管理する。ランチャーからの作品選択、`--game`、終了後の復帰を維持する。
- [StandaloneMain.cpp](../../../cmake/StandaloneMain.cpp) の配布条件を維持し、同じゲームの Entry を使う開発用 main を用意する。Launcher や Studio の生成処理を経由せず、新規ビルドから起動できることを確認する。

**完了条件**　同じゲームを Studio と開発用 main の両方から起動できる。

### Phase 3 — GearUI と GearDebug の分離

- Studio のランチャーから IME などを使う際は GearUI の公開窓口を通し、実装への相対 include を解消する。
- [GameApplication.cpp](../../../ToyKit/src/KitCore/GameApplication.cpp) の無条件の ImGuiSystem::Attach を外す。Launcher 経由と直接起動の取り付け箇所を整理する。既存の Application::InstallUI を利用する。
- ImGuiSystem が直接生成している DebugMonitor を GearDebug 側で登録する。UI の初期化、ゲーム開始、入力、終了の順序を保ち、パネル解除と GPU 計測停止を UI 破棄前に完了する。

**完了条件**　Editor を登録しない開発用ゲームでも F3・F4 が動くことを確認する。

### Phase 4 — GearEditor の分離と GameFlow の依存解消

- [GameFlow.h](../../../ToyKit/include/KitCore/GameFlow.h) から ImGuiSystem::PanelHandle と編集 UI の所有を外す。[GameFlow.cpp](../../../ToyKit/src/KitCore/GameFlow.cpp) の F9・F10 処理、Viewer の生成・再表示を GearEditor に移す。
- Kit はシーン一覧、現在のシーン、遷移要求、破棄前通知など編集側が必要とする操作だけを提供する。入力を消費したフレームでゲーム側が同じ入力を処理しないようにする。
- シーン変更・再読み込み・終了時に古いシーンを参照しないことを検証する。GameApplication にある Designer 用の未訪問シーン生成は通常起動から分離する。

**完了条件**　Kit のコードが編集 UI や ImGui を参照せず、Studio で F9・F10 と編集後のゲーム復帰が機能する。

### Phase 5 — ターゲットの完全分離・名前空間整理・最終検証

- [CMakeLists.txt](../../../CMakeLists.txt) の ToyKit 全体の再帰収集から Gear と Studio のソースを分ける。ToyKit のリンクから ToyKitImGui を外し、ImGui ターゲットと関連する include 設定は必要な構成だけで生成する。
- [ProjectTargets.cmake](../../../cmake/ProjectTargets.cmake) の Studio 無効時の分岐、ランチャー登録、macOS の MacWindow・AppKit、テスト、サンプルも点検する。Studio 無効時に従来のランチャーを使う手順には移行先を明記する。
- Phase 1 で追加した暫定のソース収集と検索パスを撤去する。CMake と Xcode の双方で依存方向を確認する。Gear の名前空間整理はビルド変更と別の差分にし、公開ヘッダーと開発手順を更新する。

## 完了条件

- [ ] Studio で RAW・ToyKit・ToyGen の作品を一覧から起動し、終了後にランチャーへ戻れる。起動設定の保存・復元、Designer の起動、`--game` 指定時の一回実行も維持する。
- [ ] Studio 無効時はランチャーも作品一覧の生成も不要。Studio 有効時も Kit 単体・GearDebug 付きの直接起動ターゲットには Studio のコードをリンクしない。
- [ ] Kit 単体と GearDebug 単体の各構成をクリーンビルドし、同じゲームで開始・遷移・終了を確認する。Studio が生成したファイルやビルドキャッシュに依存しない。
- [ ] Kit 単体はコンパイル引数、リンクマップ、公開ヘッダーに Gear・ImGui がない。GearDebug だけの構成には Editor・Launcher・Designer がない。テストを有効にしても成立する。
- [ ] SceneTests・HudTests の UI 依存部分と ActiveGamesTests を対応する構成に分ける。OverlaySmoke で F3・F4 の同時表示、個別終了、開発者モード無効時の非表示を検証する。利用できない操作は F1 ヘルプにも出さない。
- [ ] Studio では F9・F10、編集保存・再読み込み、別ウィンドウ失敗時の画面内表示、ランチャー復帰を確認する。GameplaySmoke と既存の Designer 連携テストを通す。
- [ ] OpenGL・Vulkan の両方で表示と終了を確認する。Standalone の既存の開発者モード拒否と `--smoke` を維持し、Studio 有効ビルドでも配布物に ImGui が入らないことを確認する。
