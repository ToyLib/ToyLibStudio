# Game Flow Designer 統合計画

基点は `main` の `568c1441`。作業ブランチは `feature/game-flow-designer-integration`。

## 目的

Scenario Designer のフェーズ・会話編集を母体に、Game Flow Designer でゲーム全体から個々のセリフまで編集できるようにする。KitEvent の発信元と受信先をたどり、アプリを切り替えずに進行を確認できるようにする。

## 編集単位

| 画面 | 編集対象 | 保存先（KitGear 配下） |
|---|---|---|
| Game Flow | 開始シーン、シーン遷移、ノード配置 | `GameFlow.json` |
| Phases | フェーズ遷移、出現マトリクス、会話の割り当て | `Scenes/<Scene>/Phases.json` |
| Scenario | 会話、選択肢、演出、イベント発行 | `Scenarios/` 配下の各台本 |
| イベント定義 | 定義、Signal / Slot の参照確認 | `Events.json` |

JSON 形式、KitEvent の配送規則、ゲーム実行時の遷移判定は維持する。画面ごとに選択、表示位置、下書き、保存状態を保持する。保存と再読込は対象文書に限定し、既存の検証・外部変更検出・バックアップを維持する。

## 実装順と完了条件

1. [x] **フロー編集を部品化する。** `FlowDesigner::Workspace` からグラフ、Inspector、シーン候補更新、読込・保存を切り出す。単独起動でも既存の接続編集と新規フロー作成が動くことを確認する。
2. [x] **共通の編集画面を作る。** `ScenarioDesigner::Workspace` に Game Flow を追加し、ゲーム選択、Project、EventPanel を一本化する。各画面に未保存マークを出す。タブ移動では下書きを保持し、文書の置換時は対象のみ、ゲーム変更時は全画面の未保存状態を確認する。キャンセル時は元の選択を維持する。未訪問の新規フローは変更扱いにしない。
3. [x] **階層を移動できるようにする。** シーンのダブルクリックから該当フェーズを開き、既存の会話編集への導線をつなぐ。パンくずから元の選択と表示位置に戻れるようにする。フェーズ未作成時は新規作成を案内し、明示的な保存までファイルを作らない。共用台本や直接起動では実際の移動履歴を使う。
4. [x] **Signal / Slot から参照先を開く。** 共通のイベント参照情報からフローの遷移、フェーズ条件、台本の発行箇所へ移動する。保存済み参照と下書きがずれている場合は位置を再確認し、解決できない箇所や C++・Lua の参照は所在を表示する。
5. [x] **起動経路と名称を統一する。** ランチャーには Game Flow Designer を一つ表示する。Asset Browser からは対象ファイルに応じた画面を直接開く。旧 `--game ScenarioDesigner` は会話画面への互換起動を目指す。CMake、Xcode、登録設定、テスト、各 Designer の説明を合わせて更新する。

## 検証

- 自動テストで起動先の振り分け、未保存判定、移動のキャンセル、参照先解決を確認する。既存の Scenario、GearConfig、AssetBrowser、Environment 関連テストも実行する。
- 鬼退治の複製で Field → MasterEvent → MasterTalk を往復し、出現マトリクスと会話プレビューを確認する。Title → Prologue → Field の遷移条件を確認し、保存・再起動後も一致することを確認する。
- 複数画面で同時に編集し、一つを保存しても他の下書きとファイルが変わらないことを確認する。ゲーム変更のキャンセル、外部変更、壊れた参照、フロー未作成のプロジェクトも試す。
- CMake と Xcode でビルドし、ランチャー、コマンドライン、Asset Browser から起動を確認する。

## 実装結果

統合先は `ToyKitGear/Apps/FlowDesigner/`。ランチャーには Game Flow Designer のみを登録し、旧コマンドはシナリオ画面を開く。操作手順は下記ガイドを参照。

CMake と Xcode の Debug ビルド、関連する CTest 10 件が成功した。`ScenarioTests` の `IntegratedWorkspace` は鬼退治の JSON を一時フォルダへ複製し、ImGui の画面描画、階層移動、保存の分離、参照先への移動、新規作成時のファイル状態を検証する。実ウィンドウ上のマウス操作は手動確認項目として残る。

関連資料：[Game Flow Designer](../../toykit/designers/flow.md) · [フェーズとシナリオ](../../toykit/designers/scenario.md) · [KitEvent](../../reference/toykit/04-kit-event.md)
