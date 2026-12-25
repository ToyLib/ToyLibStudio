# ToyKitGear 統合アプリの実装計画

基点は main の `a8c70f54`。作業ブランチは `feature/unified-toykit-gear`。
このコミットは計画のみ。以降は各段階でビルドと関連テストを行い、段階ごとにコミットする。

## 日常の使い方

VSCode で ToyKitGear を開き、作品を選んで制作する。ゲームは VSCode の GameApp または
既存 Xcode プロジェクトの ⌘R で起動する。ゲームを停止・再ビルドしても Gear は開いたままにする。
どちらのアプリももう一方を起動しない。保存したファイルを再読み込みするか、シーンを再起動して反映する。

| 起動単位 | 機能 |
| --- | --- |
| ToyKitGear | Asset Designer、Game Flow Designer、Asset Browser、Gear Config |
| GameApp | ゲーム選択・実行、Scene Editor（F10）、Debug Monitor。既存の ToyLua とゲーム設定も維持 |

Gear は定義と素材を扱う。Scene Editor は実際のシーンで配置、NPC・スポナー、照明、カメラ、
キャプチャ、HUD、音響を調整する。Gear の Browser から Layout を選んだら対象作品・シーンと
GameApp で開く手順を示す。ゲーム起動やシーンの二重実装は行わない。

## 設計上の境界

- 1 プロセス、1 ウィンドウ、1 つの toy::Application と ImGuiSystem で 4 画面を共有する。
  上部に作品選択、4 画面の切り替え、言語設定を置く。各画面内の既存ツリーや編集 UI は維持する。
- GameApp と Gear は共通の ToyLib、ToyKit、必要な Gear ライブラリをリンクする。
  Gear はゲーム固有の C++、GameFactories、Launcher に依存しない。GameApp には 4 画面をリンクしない。
- 開発時の正本はソースツリー。JSON・Lua・Assets の参照先と保存先を両アプリで一致させる。
  生成シェーダー、テスト用コピー、ユーザー設定は編集データと分ける。既存の作品 JSON、
  Desc、Lua、公開 API の形式を維持し、開くだけで書き換えない。Gear は ToyKit の API で検証・保存する。
- DLL 化、ホットリロード、IPC、OS への登録、配布機構は対象外。
  旧作業ブランチから一括マージしない。3 アプリの配置・コピー、実行ファイル探索、起動引数の中継は導入しない。

## 実装段階

### 1. ビルド境界と共通の起動処理

- CMake の `GameApp` と `ToyKitGear` を独立ターゲットにする。制作アプリの main は
  `TOOL_SOURCES` の一括収集から外し、共通文書処理と各画面のソースを明示する。
  `TOY_BUILD_STUDIO` は制作アプリをビルド可能にする設定として整理する。
- ルートを設定読込前に確定する。開発用の構成時ルートと IDE の作業ディレクトリを揃え、
  Gear は任意の作業ディレクトリからも起動可能にする。無効なルートから別のコピーへ切り替えない。
  GameApp の CopyRuntimeResources、POST_BUILD、PrepareRun を点検し、テスト用コピーと実行時の生成物を分離する。
- VSCode からは CMake の通常の出力先を直接使う。macOS は ToyKitGear.app、Windows は
  ToyKitGear.exe、Linux は ToyKitGear。Tools への追加配置や GameApp へのコピーは行わない。

### 2. 共通画面と Gear Config

- 作品、表示中の画面、文書を開く要求、未保存状態を共通管理する。作品の識別には Game / Sandbox を含む
  ルートパスを使う。設定の個人差分と作品別の KitGear/Settings.json を分離する。
- Gear Config を最初に移す。`config::Projects()` が列挙する未導入の作品も選べるようにし、
  初期化は明示操作時だけ行う。完了後に一覧・マウントを更新し、残りの画面を有効にする。
- UI 言語は既存の Text.h と日英切り替えを共有する。個人設定の分離が必要な場合は
  GearSettings の実装を個別に検討し、この統合で既存の設定 JSON を移行しない。

### 3. ゲーム固有 API とプレビュー

- CharacterAPI の生成をゲーム側で独立して実行できるようにする。Gear 単体のビルドはゲームの
  コンパイルを要求しない。Xcode 利用者にも VSCode の API 更新タスクを用意する。
- ゲーム未リンクでの Action、Behavior、Condition、StateGraph、イベント、シーンの解決を点検する。
  旧ブランチのカタログ検証と更新処理を必要な範囲で再利用する。未生成・破損・削除時は理由を表示し、
  下書きを保持して参照を失う保存を防ぐ。更新後にアプリ再起動なしで再検証する。
- 標準機能と Lua は通常実行する。カタログにある未リンク Action だけをプレビュー専用の登録で
  疑似実行し、「発行のみ」の吹き出しと履歴、継続・完了・キャンセルを扱う。未知の ID や
  実行不能な条件は成功扱いにしない。GameApp の挙動は変えない。

### 4. Game Flow Designer

- FlowDesigner の Session / Workspace を共有アプリに接続する。作品 → シーン → フェーズ →
  シナリオの階層、イベント定義、検証、選択、グラフ位置、未保存の下書きを維持する。
- 作品変更と文書移動の要求を分ける。外部変更の再読込は編集中の内容を破棄する前に確認する。

### 5. Asset Designer

- Character、Object、Particle、Projectile、Terrain の各編集機能を移す。
  文書履歴、関連素材への移動、Undo、プレビューの状態を画面の表示寿命から分離する。
- 非表示時は描画・入力・シミュレーションを停止する。カメラ、Actor、音声、パネル登録を
  Browser と取り合わないよう所有者を明確にし、復帰時に必要な表示だけを再構築する。

### 6. Asset Browser と画面間の移動

- Browser の探索、サムネイル、試聴、インポート、改名・削除を移す。作品と論理パスから開き先を決め、
  同じアプリ内の Designer へ渡す。すでに開いている文書は下書きを再利用する。
- 移動失敗やキャンセル時は元の選択を維持する。非表示中の音声、非同期ファイル選択の完了先、
  開いている文書の改名・削除、別アプリによる変更を検証する。

### 7. 未保存保護と並行編集

- 画面切り替えだけでは保存確認を出さない。作品変更とアプリ終了時には全画面の未保存文書を列挙し、
  保存・破棄・キャンセルを選べるようにする。保存に失敗した文書は保持し、切り替えや終了を中止する。
- GameApp と共有する文書は読込時の内容と保存直前の内容を照合する。必要な範囲で比較から書き込みまでを
  排他する。Lua と定義の複合保存、外部変更、削除、失敗時の復旧を一時コピーで検証する。

### 8. Launcher の切り離しと IDE 整理

- Launcher の ToyKit Gear カテゴリ、4 ツールのファクトリ登録、個別 Application と起動専用コードを撤去する。
  Browser の `AssetLaunch::Current()` と `nextGame` は利用箇所を確認して削除する。
  ゲーム選択、`--game`、ActiveGames、F10、Debug Monitor、ToyLua と設定画面を回帰確認する。
- VSCode は Build / Launch を GameApp と ToyKitGear に分ける。Gear を通常起動したまま
  GameApp だけを F5 でデバッグできるようにする。4 画面ごとの実行構成は作らない。
- 既存の ToyLibStudio.xcodeproj はゲーム側の実行ファイルだけを起動する。必要なライブラリは維持し、
  Apps の同期グループ、生成スクリプト、リンク対象から制作側の実装を外す。Gear 用の Scheme は追加しない。

### 9. 統合検証と利用手順

- クリーンなビルド先で各ターゲットを個別にビルドする。ゲーム固有コード変更で Gear が再リンクされず、
  Gear の画面変更で GameApp が再リンクされないことを確認する。Studio 無効・単一ゲーム構成も検証する。
- 旧ブランチの未追跡アプリやコピーがない環境で VSCode と既存 Xcode の手順を検証する。
  2 アプリ同時起動、ゲーム停止・再ビルド、4 画面の往復、未保存終了、未導入作品の初期化を試す。
- 一時プロジェクトで両方向の保存・再読み込みを確認する。実行中の Gear で API 更新、未リンク Action の
  疑似実行、履歴、実ゲームとの差を確認する。関連する LauncherTests、StudioTests、GearTests、
  Behavior 診断、翻訳監査、GL / Vulkan の Smoke を更新して実行する。
- 開発者向け手順と各ツールの操作ガイドを更新する。既存作品の JSON 差分がないことを確認する。
