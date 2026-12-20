# Phase 14.6　Behavior Designer の独立ウィンドウ（案 A）

Character Designer で選んだ一人を、モデルと行動の両面から編集する。
ランチャーの項目、キャラクター選択、3D ビュー、保存先は増やさない。

## 14.6.1　ウィンドウ基盤

ImGuiSystem の共用 Editor は複数パネルを切り替えるため、そこへ登録すると
親と同時表示できない。Monitor と同様に独立した SDL ウィンドウ、ImGui
コンテキスト、SDL Renderer、IME を持つツール枠を一つ用意する。
親子関係は Workspace の所有権で表す。メインが GL / Vulkan のどちらでも
同じ経路を使う。親がオーバーレイでも子は独立させ、生成失敗時は親内に戻す。
描画中の破棄を避け、次の入力準備時にハンドルの寿命を反映する。

## 14.6.2　編集とプレビュー

- Behavior Designer ボタンで開き、再押下で前面へ。タイトルに対象を表示。
- Workspace が CharacterData、BehaviorDesigner、RuntimePreview を一つずつ保持。
  子の表示中は対象の変更・複製や別テストの開始を親で止め、モデル設定と
  ビューポートは利用可能にする。親パネルを閉じても Workspace は存続する。
- 子の上部に対象・保存・再読込・Test draft、左に State、右に実装別の設定と
  Lua、遷移を配置。テスト中は子に再生操作と履歴、親のビューに動作を表示。
- × と Back はプレビューを停止し下書きを保持。破棄は明示的な再読込か
  既存の切替確認で行う。アプリ終了をまたぐ下書き復元は対象外。
- データ形式、ゲーム側のリンク要件、実行時の挙動は変更しない。

## 14.6.3　検証

実ウィンドウで親、子、F4 の共存、閉じる操作、再生成、所有者解放を検証。
既存の保存・再読込・ドラフト再生テストと Studio ビルドを確認する。
手動では Ninja の Lua を変更してテスト中に ×、再度開いて変更が残ること、
別キャラクターに変更後に古い下書きが混入しないことを確認する。

### 検証結果

macOS arm64 の CMake と Xcode Debug でビルド。CTest 36 件が成功。
OpenGL と Vulkan で OverlaySmoke、StarRelaySmoke、GameplaySmoke、
character_workflow.py が成功した。実ウィンドウの寿命は OverlaySmoke、
Lua への変換後に ImGui コンテキストを作り直して Test draft を実行する経路は
DesignerRuntime で個別に検証した。Ninja を使った手動操作とウィンドウ生成失敗時の
フォールバックは未確認。
