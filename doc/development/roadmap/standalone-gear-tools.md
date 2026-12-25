# Gear 制作ツールの独立アプリ化と GearSettings 移管計画

基点は `main` の `b738ac36`。作業ブランチは `feature/standalone-gear-tools`。
この計画では実装を段階ごとにコミットする。

## 開発中の使い方

ゲームの停止、再ビルド、デバッグ再開を繰り返しても、制作ツールの下書き、選択、履歴を維持する。
たとえば Asset Browser で OniTaiji の Master を選んで Asset Designer で開き、
Game Flow Designer で Field の遷移を編集しながら GameApp をデバッグできるようにする。

| 起動単位 | 担当 |
| --- | --- |
| GameApp | ゲーム、実行中の Scene Editor（F10）、Debug Monitor |
| GameFlowDesigner | シーン遷移、フェーズ、イベント、シナリオ |
| AssetDesigner | Character、Object、Particle、Projectile、Terrain とプレビュー |
| AssetBrowser | 素材の探索、確認、管理、編集先の起動 |

3 アプリは個別の実行ファイルとし、macOS では各々を .app にする。Launcher は既存の GameApp 側に残し、
3 アプリの起動窓口を兼ねる。Gear Config は現在の起動形態を維持し、共通設定を利用する。
Launcher 自体の分離や Gear Config の統合は今回の範囲外とする。

## 設定とデータの境界

- ToyKitGear の GearSettings に言語の読み込み、取得、変更、保存、外部変更の再読み込みを集約する。
  初期の対象は `ui.language`（`ja` / `en`、既定値は `ja`）。テーマやセッション復元は後続課題とする。
- 配布する既定値は `ToyKitGear/Settings/Gear_Settings.json`、個人の上書きは OS のユーザー設定領域に置く。
  macOS は `~/Library/Application Support/ToyLibStudio/Gear_Settings.json`。
  他の対応 OS では同一の組織名・アプリ名でユーザー別の保存先を解決する。ビルド構成、ゲーム、起動元で分けない。
- 移行時は追跡対象の `ToyLib/Settings/Application_Settings.json` から `developerMode.language` だけを除く。
  `enabled`、`editorWindow`、ゲーム本編の言語は対象外。Git 管理外の
  `Game/Settings/System/Application_Settings.json` を自動編集しない。
  既存の英語利用者向けに、新設定で一度 English を選ぶ手順を記載する。旧キーの読取・同期・フォールバックは残さない。
- ゲームの制作データ、既存の KitGear JSON、Desc、Lua、公開 API の形式を維持する。
  C++、Lua、JSON の共通処理は ToyKit の API に集約し、Gear は同じ API で検証・保存する。
  プロジェクトを開くだけで JSON を再生成しない。

## 実装段階

### 1. GearSettings の実装と移管

設定ファイルの解決と読み書きを UI から分離し、テストで一時ディレクトリを指定できるようにする。
書き込み時はプロセス間で排他し、最新ファイルを読み直して変更項目だけを反映し、同じディレクトリの
一時ファイルから置換する。破損時は通知して元ファイルを保護する。保存失敗時は現在の表示と保存状態を区別する。
`ImGuiSystem.cpp` の LoadLanguage と Launcher の SettingsPanel で重複する処理を置き換え、
旧設定項目の削除と新しい既定値の配布を同じ段階で行う。

### 2. 共通の言語切り替え

Launcher、Gear Config、3 アプリ、ゲーム内エディタの設定入口を共通化する。
選択元では保存成功後の次フレームから反映し、他プロセスではフォーカス復帰時、ゲーム内ではエディタ再表示時にも再読込する。
既存の Text.h、TextJa.inc、英語で固定した ImGui ID を使う。
開いている文書、選択、未保存のゲーム設定を維持し、フォントとキャッシュの切り替えを確認する。

### 3. 共通起動処理とビルド境界

`CMakeLists.txt` と `cmake/ProjectTargets.cmake` の TOOL_SOURCES、StudioTools、StudioDocuments、
ゲーム登録・生成処理、リソースコピー、Smoke ターゲットを棚卸しする。各アプリの main とソース集合を明示し、
共有の初期化・終了、プロジェクト探索、引数解析を分離する。共通コードから GameProjects、ゲーム用ファクトリ、
Launcher のグローバル状態への依存を外す。個別ターゲットのビルドにゲーム本体を要求しない。

起動引数案は `--root <repo>`、`--game <id>`、`--asset <logical-path>`、`--scene <id>`。
明示されたルートを優先し、開発ビルドでは生成したルート情報と実行ファイル位置を使う。
Finder からの起動でも作業ディレクトリに依存しない。未指定ならプロジェクト選択を表示する。
Game と Sandbox の同名候補、ルート外へのパス、不明な ID は誤って別の対象を開かず理由を表示する。
フォント・シェーダー等の実行用資源と、各プロセスで共有するソース側の編集先を分ける。
GameApp の開発時の読み込み先も照合し、コピー先への誤保存や再ビルドによる上書きを防ぐ。

### 4. GameFlowDesigner の独立

FlowDesigner の Workspace に起動要求を渡し、ツリー、文書、未保存確認、グラフ操作を維持する。
ゲーム指定のみ、シーン指定、シナリオファイル指定で対応する階層を開く。
ゲーム未リンク時もプロジェクトの定義からイベント参照と保存済みプロジェクトの検証を行えることを確認する。

### 5. AssetDesigner の独立

5 種の編集、履歴、関連素材への移動とプレビューを単体で動かす。
CharacterRegistry のゲーム登録と生成済み CharacterAPI.json の利用箇所を分ける。
ゲーム固有の C++ 実装が必要な動作は GameApp で確認する。単体で実行できない処理とメタデータ不足は明示し、
未知の定義や参照を欠落させる保存を防ぐ。共通機能と Lua のプレビューを回帰検証する。

### 6. AssetBrowser の独立と編集先の起動

共通のプロセス起動 API に実行ファイルと引数配列を渡し、空白・日本語を含むパスを扱う。
Browser を開いたまま対象の Designer を起動する。初期実装では要求ごとに新規プロセスを起動する。
シーン編集は GameApp の対象ゲーム・シーンを起動してゲーム内エディタに渡す。
起動先が未ビルドの場合や起動失敗時は対象と対処を表示し、選択状態を保持する。

### 7. Launcher の接続と旧経路の撤去

3 アプリの項目を外部起動に切り替え、起動元の終了やゲームループの切り替えを不要にする。
対象のゲームファクトリ登録、AssetLaunch::Current()、nextGame によるツール間の受け渡し、
GameApp への 3 アプリのリンクを撤去する。ゲーム・Gear Config 等で必要な経路は維持する。
各段階で移行済みの対象に二重の実装を残さず、最後に登録、リンク、起動先を照合する。

### 8. Xcode・CMake・VSCode の開発導線

- Xcode は CMake から各アプリの Scheme を生成する。通常は GameApp でデバッグし、ツールは Finder や Dock から起動する。
  ツールのデバッグ時だけ対象 Scheme を選ぶ。Debug / Release ごとの実行ファイル解決を確認する。
- CMake は個別ターゲットと 3 アプリをまとめる `GearTools` を提供する。
  `cmake --build build --target GearTools` と `cmake --build build --target GameApp` を独立させる。
- VSCode は既存の tasks.json と launch.json に各アプリの通常起動・デバッグ、3 アプリの一括起動を追加する。
  ゲームの F5 再実行でツールを終了させない。既存の設定を保持し、利用手順を開発文書に記載する。

### 9. 並行編集と最終検証

保存時には読み込み時点とディスクの内容を比較し、同時保存の確認と書き込みを排他する。
外部変更を検出したら下書きを保護し、再読み込み、別名保存、キャンセルなど文書に応じた選択肢を示す。
Browser の改名・削除、複数ファイル保存、ゲーム内エディタとの共有対象も確認する。
ゲームへの反映は既存の再読み込みやシーン再起動を使い、常時監視による自動反映は範囲外とする。

## 完了条件

- 一時環境で設定の初回起動、不正値、破損、保存失敗、別プロセスの変更、日英切り替え、旧キー非参照をテストする。
- 3 アプリを個別ビルドし、GameApp と同時に開く。ゲームだけを停止・再ビルドしても各アプリと下書きが残る。
  ゲーム固有の C++ 変更で 3 アプリが再リンクされないことをビルドログで確認する。
- Launcher、Finder、Xcode、VSCode、任意の作業ディレクトリから同じプロジェクトと設定を参照できる。
  Browser から両 Designer とゲーム内編集を開き、終了順を変えても他のアプリが継続する。
- テスト用コピーで外部更新、同時保存、削除、保存失敗を再現し、無断上書きや下書き消失がないことを確認する。
- GearTests、StudioTests、LauncherTests、GearTranslationAudit と関連 Smoke を実行する。
  Studio 無効、単一ゲーム、対応する描画バックエンドの構成を検証し、ゲーム配布物に制作アプリや個人設定を含めない。
- 各段階で差分を点検し、設定移管と IDE 設定以外の既存 JSON に変更がないことを確認する。
