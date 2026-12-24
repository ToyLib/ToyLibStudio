# ToyKit と ToyKit Gear の分離計画

ビルド手順は [CMake のビルド単位](../architecture/toylib-toykit.md#cmake-のビルド単位) を参照。

## 目標

ToyKit を Gear から独立させ、必要な利用者だけが GearDebug を組み込めるようにする。作品の起動には既存の GameApp を使う。単体配布、開発用 main の新設、作品ごとの実行ターゲット追加は対象外とする。

| 構成 | 構成要素 | 起動と確認項目 |
|---|---|---|
| Kit 単体 | ToyKit | シーン遷移・入力・HUD・Lua をテスト。F3・F4 の表示なし |
| Kit + GearDebug | ToyKit、GearDebug | 開発者モードで F3 の簡易表示・プロファイラーと F4 の詳細モニターを利用。F9・F10 や Designer は不要 |
| Studio | Studio のランチャー、ToyKit、GearDebug、編集ツール | ランチャーと直接起動を維持。GearEditor を有効にした管理対象のゲームで、開発者モード時に F9・F10 が使える |

計測は引き続き ToyLib が担う。Kit 単体でも `GetCompletedFrameStats()` は利用できる。初回の分離では簡易 FPS 表示を二重実装しない。ToyLib RAW と ToyGen の単体利用にも新しい依存を追加しない。

## Lua と制作 GUI の役割

ToyKit では、ゲーム制作者が主に Lua でゲームロジックを書けるようにする。現在の Behavior・State 制御を起点に、将来はシーンやゲームルールにも対象を広げる。C++ からの実装・拡張も引き続き支える。今回の分離では Lua API の拡張や Lua だけでの作品起動は扱わない。

| 担当 | 判断基準 | 例 |
|---|---|---|
| ToyKit | ゲームを実行するために必要な機能 | Lua 実行環境、API 登録、Behavior・State 制御、プレイヤー向けの HUD・メニュー |
| ToyKit Gear | 制作者がゲームを編集・観察・検証するための GUI | Lua エディタ、補完候補の表示、プレビュー操作、シーン編集、デバッグ表示 |
| ToyLib Studio | 複数の作品と制作ツールを統合する入口 | ランチャー、起動設定、Designer の登録と起動 |

例えば Designer で Lua の行動をプレビューするとき、Gear が編集画面と再生操作を提供し、ToyKit が本編と同じ API で行動を実行する。GUI を使わずに書いた Lua も同じ経路で実行できるようにする。依存検査や素材の検証は画面なしで実行できる状態を保つ。

この区分は今後の設計方針とする。Designer、Asset Browser、Gear Config は `ToyKitGear/Apps/` に置き、Studio のランチャーから起動する。

## ランチャーは ToyLib Studio が所有する

ToyLib Studio は ToyLib RAW、ToyKit、ToyGen の作品と各 Designer をまとめて起動する統合アプリケーションとする。利用者の入口は従来のランチャーのまま維持する。

| 担当 | 責務 |
|---|---|
| Studio | 作品・ツールの登録と一覧表示、起動設定、描画バックエンドの選択、`--game` による直接起動、終了後のランチャー復帰 |
| ToyKit Gear | Studio やテストから使える UI 基盤、デバッグ表示、編集機能を提供する |
| ゲーム側 | Studio の登録に使う Entry を提供する |

Studio が Gear の機能を選んで組み込む。ToyKit と Gear から Studio の登録一覧やランチャーを参照しない。GearLauncher ターゲットは作らない。

## 依存関係と配置

矢印はリンクする側から利用先を示す。Gear は製品群の名称とし、一括リンクを要求しない。

```text
ゲーム本体 → ToyKit → ToyLib
ToyKit → ToyKitLua
GearDebug のテスト → GearDebug
ToyLib Studio（ランチャー・作品登録・起動設定）
  → 登録したゲーム + GearUI + GearDebug + GearEditor + StudioTools

GearDebug  → GearUI + ToyKit
GearEditor → GearUI + ToyKit
GearUI     → ToyLib + GearImGui
```

- **ToyKit** はゲームの実行、シーン遷移、プロジェクトの読み込み、Lua を担当する。公開ヘッダーも実装も Gear と ImGui を参照しない。
- **GearUI** は内部ターゲット。ImGui の初期化、描画、入力、IME、パネル登録を共用する。Debug と Editor が同時に有効でもゲーム側の UI を一度だけ取り付ける。Editor 専用の別ウィンドウ処理は依存を調べて分ける。
- **GearDebug** は DebugMonitor、F3・F4、統計の表示と GPU 計測の操作を担当する。Editor、Launcher、StudioDocuments、Designer のいずれにも依存させない。
- **GearEditor** は SceneViewer、Scene Selector、F9・F10、編集時の入力制御と再読み込みを担当する。既存の StudioTools と StudioDocuments は最初は維持する。
- **KitStudio** はファイルごとに判断する。GearPaths のマウント・ID 検証や TerrainAsset など、ゲームも読むものは Kit に残す。AssetLaunch の起動要求は起動側で解釈し、必要な初期シーンなどを Kit に渡す。既存のファイル形式とプロジェクトパスを維持する。

CMake と Xcode のターゲット名は機能別ディレクトリ名に揃え、外部ライブラリの Dear ImGui は `GearImGui` とする。Gear の名前空間は `toy::kit::gear`。実装ファイル内では `namespace gear = toy::kit::gear;` と短縮できる。旧名前空間からの転送は設けない。

## 作品の起動方法

引数なしの `GameApp` ではランチャーを表示する。`GameApp --game StarRelay` または `GameApp --game=StarRelay` では、登録済みの作品を一度だけ実行する。未登録の ID は従来どおり作品選択に戻す。

`TOY_BUILD_STUDIO` は制作ツールの有無を制御し、OFF でも GameApp の作品選択を維持する。Kit と GearDebug の独立性はテストターゲットのリンク構成で確認する。

## 移行手順

先にディレクトリを分け、次に起動・表示・編集の依存を順に解消する。上記の依存図とビルド設定は Phase 5 完了時の構成を示す。

### Phase 1 — ディレクトリ分離と現行ビルドの維持

移動前に [既存の ImGui 移行記録](toykit-imgui-overlay.md) と現行テストを基に、起動・終了、F3・F4 の独立操作、F9・F10 の排他、編集終了とゲーム復帰の挙動を記録する。

| 移動前 | 移動先 | 対象 |
|---|---|---|
| ToyKit の KitDeveloper | ToyKitGear の GearUI | ImGuiSystem、描画、IME などの共通処理 |
| ToyKit の KitDeveloper | ToyKitGear の GearDebug | DebugMonitor、プレビュー、計測表示 |
| ToyKit の KitEditor | ToyKitGear の GearEditor | SceneViewer、編集パネル |
| `ToyKit/External/imgui/` | `ToyKitGear/External/imgui/` | ImGui 本体とバックエンド |
| ToyKit の KitLauncher | `Studio/Launcher/` | ヘッダー、実装、起動設定、ウィンドウ管理 |
| `Game/RegisterGame.cpp` | `Studio/RegisterGame.cpp` | 作品登録の入口 |

- Gear は `ToyKitGear/include/` と `ToyKitGear/src/` の下に同名の機能別ディレクトリを置く。複数の責務を持つファイルはこの段階で分割しない。KitStudio と各ゲームの Entry は据え置く。
- ファイル移動と必要な参照修正だけを独立した変更にする。テストの相対 include、CMake のソース収集・除外、Xcode のファイル参照・検索パスを更新する。移動後も各ソースを従来と同じターゲットで一度だけコンパイルする。
- リンク関係、名前空間、API、動作は維持する。ToyKit から Gear への一時的な参照は Phase 3〜5 で解消する。

**完了条件**　既存の CMake・Xcode 構成でクリーンビルドし、移動前と同じテストと起動操作で差がないことを確認する。

### Phase 2 — Studio ランチャーの独立

- Studio が GameFactories.h の生成・登録と起動設定を管理する。ランチャーからの作品選択、`--game`、終了後の復帰を維持する。
- ランチャーの実装を ToyKit のビルド対象から外し、Studio 側でビルドする。既存の main と作品の Entry を使う。

**完了条件**　ランチャー経由で作品から戻れる。`--game` では同じ作品を起動し、終了時にランチャーを表示しない。

### Phase 3 — GearUI と GearDebug の分離

- Studio のランチャーから IME などを使う際は GearUI の公開窓口を通し、実装への相対 include を解消する。
- [GameApplication.cpp](../../../ToyKit/src/KitCore/GameApplication.cpp) の無条件の ImGuiSystem::Attach を外す。Launcher 経由と直接起動の取り付け箇所を整理する。既存の Application::InstallUI を利用する。
- ImGuiSystem が直接生成している DebugMonitor を GearDebug 側で登録する。UI の初期化、ゲーム開始、入力、終了の順序を保ち、パネル解除と GPU 計測停止を UI 破棄前に完了する。

**完了条件**　Editor を登録しないテスト構成でも F3・F4 が動くことを確認する。

#### Phase 3 の確認手順

`BUILD_TESTING=ON` の通常構成で `cmake --build build --target GearDebugSmoke OverlaySmoke GameplaySmoke` を実行する。ビルド先のリソースをテスト用に複製し、そのディレクトリから各実行ファイルに `GL` または `VK` を渡す。

- [GearDebugSmoke](../../../tests/Smoke/GearDebugSmoke.cpp) は DebugMonitor だけを登録する。開発者モードで F3・F4 の同時表示と個別終了を確認する。開発者モードを無効にした場合はモニターを生成しない。
- [OverlaySmoke](../../../tests/Smoke/OverlaySmoke.cpp) は SceneViewer も登録する。開発者モードで画面内と別ウィンドウの両方を試す。別ウィンドウは描画を間引くため、F4 再表示後の複数フレームで描画時間を確認する。
- Phase 3 時点の一時的な一括ビルドは Phase 5 で撤去。

### Phase 4 — GearEditor の分離と GameFlow の依存解消

Phase 3 の登録 API を使って、作品ごとの構成を固定する。次に F9・F10 の処理を段階的に移す。各段階はビルドと回帰テストが通る単位で区切る。

標準アセットの所属は保留とする。今回の作業では素材の配置、マウント名、保存形式を変更しない。名前空間とビルドターゲットの整理は Phase 5 で扱う。

#### 作品ごとの構成

| 作品 | 構成 | 検証する使い方 |
|---|---|---|
| [StarRelay](../../../Game/StarRelay/GameApp.cpp) | Kit 単体 | Gear を使わずプレイと再開ができる |
| [OniTaiji](../../../Game/OniTaiji/src/GameApp.cpp) | Gear フル | 複数シーンを編集し、保存・再読み込み後にプレイへ戻れる |

Gear フルは GearUI を共有する GearDebug と GearEditor の両方を指す。Designer 群は引き続き Studio から別途起動する。両作品ともゲームロジックから Gear を参照せず、Lua、レイアウト、HUD、シーン定義は ToyKit が読み込む。

#### 4.1　Studio で作品ごとの開発機能を登録する

[StarRelay 移行計画](star-relay-cpp-desc.md#phase-7-の分割) に従い、一覧・直接起動・AssetBrowser からの遷移で同じ構成を使う。StarRelay は開発 UI を登録しない。OniTaiji は開発者モードと KitGear 管理対象の条件を満たす場合にシーンを編集できる。

#### 4.2　GameFlow が公開する操作と通知を決める

- [GameFlow](../../../ToyKit/include/KitCore/GameFlow.h) は `CurrentScene()`、`CurrentRegisteredID()`、`IsSceneReady()`、`CanRequestChange()` を公開。F9 は登録一覧と登録 ID を使い、登録済みシーンの再開は `RequestRestart()` に統一する。
- [シーンの状態と通知](../../reference/toykit/01-kit-core.md#シーンの状態と通知) に従い、最初の予約成立、操作可能、終了の順に必要な処理を行う。購読側が解除用ハンドルを保持し、終了時はシーン解放前に画面を閉じて購読を解除する。画面と購読の所有権は 4.3、4.4 で GearEditor へ移す。
- [SceneTests](../../../tests/ToyKit/SceneTests.cpp) で Gear 未登録時の別名登録、予約の上書き、初期化中の再遷移、購読解除、終了順序を検証する。

#### 4.3　F9 のシーン選択を GearEditor に移す

- GearEditor の [SceneSelector](../../../ToyKitGear/include/GearEditor/SceneSelector.h) が選択画面、パネル、未保存確認を所有する。SceneViewer が保持し、一覧の表示中だけ GameFlow の通知を購読する。遷移予約成立時と終了時に閉じて購読を解除する。
- GameFlow の公開ヘッダーから F9 専用 API と ImGui の型を削除。入力判定は 4.4 で移す。
- SceneEditorTests で F9・Esc と遷移・終了時の解放、OverlaySmoke で登録順、再読み込み、別シーンへの移動、未保存確認のキャンセルと破棄を検証する。

#### 4.4　F10 と編集セッションの寿命を GearEditor に移す

- [SceneViewer](../../../ToyKitGear/src/GearEditor/SceneViewer.cpp) が F9・F10 と編集セッションを管理する。Studio は Gear フルの GameApplication に対し `GetGameFlow()` で接続する。ImGuiSystem が SceneViewer を所有し、GameFlow の終了通知で購読を解除してから UI を破棄する。
- UIStack の処理後、`IApplicationUI::ProcessInput` が消費した入力は Actor とゲーム側のフックに渡さない。ポーズ操作を含む通常のシーン入力は Kit に残す。
- 予約成立時だけ編集を閉じる。OverlaySmoke で無効な遷移先、再読み込み、連続予約、F9 と F10 の両方を開いた状態での終了を確認する。
- Stage の自動表示は Studio が渡した登録 ID と最初の Ready が一致した場合に限る。起動シーンの選択とファイル生成の分離は 4.5 で行う。

#### 4.5　制作ツールからの起動を通常プレイから分ける

- [Studio の起動処理](../../../Studio/Launcher/SceneSetup.h) は、Gear フル・開発者モード・KitGear 管理中の条件がそろった場合だけ未訪問シーンのフォルダを準備する。Gear Config の保存先を使い、既存ファイルを保持する。
- [AssetLaunch](../../../Studio/Launcher/AssetLaunch.h) は Studio が管理する。ゲーム宛ての編集要求はランチャーで消費し、Designer 宛ての選択は対象ツールに引き渡す。対象作品、論理パス、Layout.json の存在を確認し、編集可能な場合だけ開始シーンを指定する。
- [GameApplication](../../../ToyKit/src/KitCore/GameApplication.cpp) はシーン登録後に起動側の指定を一度だけ受け取り、登録内容と GameFlow.json に従って開始先を決める。GearEditor は指定 ID が最初の Ready と一致した場合だけ Stage を開く。
- LaunchModeTests・GearConfigTests で通常起動、無効な要求、保存先、次回起動への持ち越しを検証する。OverlaySmoke は初回 Stage 表示と再読み込み後の非表示も確認する。

#### Phase 4 の作品別動作確認

未チェックの項目は一連の操作を通して確認する。末尾の全体完了条件とは別に記録する。

- [x] ToyKit と両作品のゲームコードが Gear や ImGui を参照しない。
- [ ] ランチャーと `--game` の両方で、StarRelay は Kit 単体、OniTaiji は Gear フルで起動する。
- [ ] StarRelay は Kit 単体でプレイ・HUD・ポーズ・リスタートが動作する。ツールからの遷移でも開発 UI を登録しない。
- [ ] OniTaiji は開発者モードで F3・F4・F9・F10 が使える。未保存変更の確認、シーン遷移、編集後のゲーム復帰を検証する。Gear を外したテストでもゲーム進行が成立する。

### Phase 5 — ターゲットの完全分離・名前空間整理・最終検証

- [CMakeLists.txt](../../../CMakeLists.txt) の ToyKit 全体の再帰収集から Gear と Studio のソースを分ける。ToyKit のリンクから GearImGui を外し、ImGui ターゲットと関連する include 設定は必要な構成だけで生成する。
- [ProjectTargets.cmake](../../../cmake/ProjectTargets.cmake) の Studio 無効時の分岐、ランチャー登録、macOS の MacWindow・AppKit、テスト、サンプルも点検する。制作ツール無効時にもランチャーを維持する。
- Phase 1 で追加した暫定のソース収集と検索パスを撤去する。CMake と Xcode の双方で依存方向を確認する。Gear の名前空間整理はビルド変更と別の差分にし、公開ヘッダーと開発手順を更新する。

ビルド分離後の検証では Kit 単体と GearDebug のコンパイル引数・リンクマップを確認。SceneCaptureTests、HudTests、SceneTests は Kit 単体、CameraDiagramTests は GearDebug、SceneEditorTests、HudEditorTests、LayoutTests は Gear、ActiveGamesTests と LaunchModeTests はランチャー構成で実行する。

macOS の検証では、テスト専用の入力で OniTaiji、StarRelay、StarRelayRaw、Minesweeper を順に選んでランチャーへの復帰を確認。GL・Vulkan で初回のレイアウト保存と再読み込みを確認し、別ウィンドウ用レンダラーの初期化を失敗させた場合もゲーム内に編集画面が表示された。設定の保存・復元はテスト用の設定ファイルで確認した。

## 完了条件

- [x] Gear・ImGui をリンクしない ToyKit のテストで Lua の行動とゲーム内 HUD が動作する。Lua の実行に Designer の起動を必要としない。
- [x] Studio で RAW・ToyKit・ToyGen の作品を一覧から起動し、終了後にランチャーへ戻れる。起動設定の保存・復元、Designer の起動、`--game` 指定時の一回実行も維持する。
- [x] Kit 単体と GearDebug 付きのテストをクリーンビルドし、Studio の登録処理やランチャーがリンクされないことを確認する。
- [x] Kit 単体はコンパイル引数、リンクマップ、公開ヘッダーに Gear・ImGui がない。GearDebug だけの構成には Editor・Launcher・Designer がない。テストを有効にしても成立する。
- [x] SceneTests・HudTests の UI 依存部分と ActiveGamesTests を対応する構成に分ける。OverlaySmoke で F3・F4 の同時表示、個別終了、開発者モード無効時の非表示を検証する。利用できない操作は F1 ヘルプにも出さない。
- [x] Studio では F9・F10、編集保存・再読み込み、別ウィンドウ失敗時の画面内表示、ランチャー復帰を確認する。GameplaySmoke と既存の Designer 連携テストを通す。
- [x] OpenGL・Vulkan の両方で表示と終了を確認する。

## 次の作業案　スターターの主人公 ID を選べるようにする

現状は新規ゲームの生成と Gear Config が標準ひな形に `Player` と `NPC` を使う。既存作品の ID を維持しながら、新しい作品では作者が選んだ ID を一貫して使えるようにする。

- [ ] [新規ゲーム生成](../../../cmake/NewGame.cmake) と [Gear Config の標準素材](../../../ToyKitGear/Apps/GearConfig/StandardAssets.h) で、ひな形の選択と生成先の ID を分ける。
- [ ] [キャラクター定義](../../../ToyKit/Assets/Templates/Characters/Player.json) の `id`・`stateGraph`、[グラフ](../../../ToyKit/Assets/Templates/StateGraphs/Player.json) の `id`、両ファイル名に同じ設定を反映する。
- [ ] [初期配置](../../../ToyKit/Templates/Starter/KitGear/Scenes/Run/Layout.json) の `type` と [生成処理](../../../ToyKit/Templates/Starter/Scenes/RunScene.h.in) の `SpawnLayoutPlayer` を一致させる。
- [ ] 既定値と任意の ID の両方で新規作成、起動、Designer での再読み込みを検証する。StarRelay の `Toby` と OniTaiji の `Momotaro` は各作品の設定として保持する。
