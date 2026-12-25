# ToyLua と Behavior Designer の Lua エディタ共通化

基点は main の `67350e61`。作業ブランチは `feature/shared-lua-editor`。
第1〜10段階を実装済み。依存方向は ToyLua → GearUI とし、命令の定義と実行環境は ToyLua が保持する。

## 目的と境界

両画面で同じ入力、描画、診断、編集ショートカットを利用する。既存の Lua と JSON、
公開 API、Desc、保存形式は変更しない。外部エディタや Lua 言語サーバーは必須にしない。

| 所有者 | 責務 |
| --- | --- |
| GearUI | 本文入力、行番号、描画、IME、カーソル、選択、構文診断、補完表示、検索、倍率 |
| ToyLua | タブ、Workspace、自動保存、サンプル、Commands.h、Canvas、コンソール、F5 実行と F6 プレビュー |
| Behavior Designer | キャラクター・状態の選択、フック挿入、Action 解析、下書き、明示保存・破棄、実行プレビュー |

本文の所有権は呼び出し側の文字列に置く。エディタは文書識別子と編集状態を扱い、
変更の有無を返す。補完・置換・外部からの挿入も同じ変更通知を通す。
描画だけでは保存・実行しない。文書切替時には別文書の Undo、検索結果、診断を持ち込まない。
ImGui コンテキスト再生成時には古い ID、フォントや内部状態へのポインタを使わない。

## 実装段階

### 1. 解析と表示設定の配置

- CharacterDesigner の LuaSource.h と LuaEditorStyle.h を ToyKitGear/include/GearUI に移す。
  LuaSource は ImGui 非依存を維持し、LuaAssist、Project、ToyLua、テストの参照を更新する。
- LuaActionScan は現在 ToyKit のみにリンクする。ヘッダー検索パスを調整し、StudioDocuments、
  BehaviorProjectTests を含めて解析だけの利用に描画ライブラリを要求しない。
- CMake と Xcode の登録、Studio 無効時の ToyLua のビルドを確認する。

### 2. 共通の本文編集部品

- GearUI に LuaEditor.h と実装用の LuaEditor.cpp を追加する。InputTextMultiline、色付き本文、
  行番号、可視行の切り出し、横・縦スクロール、選択、Undo/Redo、IME を集約する。
  imgui_internal.h を必要とする本文描画の処理を実装側に閉じ込める。
- 文書を開く、描画する、指定行へ移動する、フォーカスを確認する、再描画の必要性を返す操作を用意する。
  入力直後に色を更新し、既存の約 200 ms の遅延で構文チェックする。待機中も ToyLua が再描画できるようにする。
- UTF-8 のバイト位置と表示上の列を区別する。空文書、行末、長い行、日本語の選択とエラー移動をテストする。

### 3. 両画面への移行

- Playground::drawEditor と CharacterDesigner の LuaEditor::Draw を共通部品に移行する。
  既存の補完やヘルプは呼び出し側から渡せるようにし、両画面を切り替えた時点で重複描画を削除する。
- ToyLua のタブ切替・自動保存・F6 復帰と、Behavior の Lua 化、Action 利用状況の更新、
  下書きのプレビュー・保存・破棄を確認する。Esc で編集中の本文が巻き戻らないようにする。
- 専用ウィンドウ、埋め込み表示、実行プレビュー中の編集で同じ部品を使う。

### 4. 表示と診断の統一

- Xcode 風配色、初期文字サイズ 20、等幅フォントと日本語フォールバックを共通化する。
  Launcher の他の画面のフォントは維持する。
- 現在行、行・列、行数、確認中、構文エラーと移動ボタンを揃える。エラー行と選択範囲の視認性を優先する。
  追加する共通 UI の文言は GearUI の日英対訳表で管理する。

### 5. コード編集操作

- Enter のインデント継承、Tab / Shift+Tab の複数行字下げ、Cmd/Ctrl + / のコメント切替、
  括弧・引用符の補完と対応箇所の強調を追加する。
- 文字列・コメント・IME 変換中の誤挿入を防ぐ。選択範囲を維持し、操作単位で Undo できるようにする。
  function、if、for 等の end 自動挿入は既存の end と重複しない条件をテストしてから有効にする。

### 6. 補完と API ヘルプ

- LuaCompletion.h で候補名、置換範囲、挿入文字列、挿入後のカーソル位置、シグネチャ、説明の受け渡しを定義する。
  GearUI は候補の表示・選択とヒント表示を担当し、作品やレジストリを直接参照しない。
- ToyLua は Commands.h から命令を提示する。Behavior は既存の Character API と CharacterRegistry、
  LuaAssist を利用し、ctx: のメソッドと ctx:request の Action ID・引数候補を提示する。
  API 定義の二重管理を避け、選択中の作品やキャラクターが変わったら候補を更新する。
- 候補表示中は上下キーで選択、Tab / Enter で確定、Esc で閉じる。通常時の字下げ・改行と区別する。
  既存の括弧や引用符を重複挿入しない。コメントや一般文字列と Action ID の文字列を区別する。

### 7. 検索・置換・行移動

- Cmd/Ctrl + F、前後の一致箇所への移動、選択語の強調、単一置換・全置換、行番号指定を追加する。
  最初は開いている文書内の文字列検索を対象とする。空検索、置換後の再一致、日本語、Undo を検証する。

### 8. フォント倍率とショートカット

- Cmd/Ctrl + プラス・マイナス・0 で本文を拡大・縮小・初期化する。倍率はメモリ上に保持し、
  UI の OS 倍率とは独立させる。行番号、キャレット、選択、IME 候補位置も追従させる。
- フォーカスのあるエディタのみが操作を受け取る。IME、補完、検索、本文、親画面の順で入力の競合を確認する。
  F5、F6、保存、プレビュー停止、ウィンドウを閉じる操作は各画面の責務とする。

### 9. 回帰検証と整理

- 旧ヘッダー、不要になった描画・入力処理、互換用の転送や未使用キーを残さない。
  ToyLua の README と Character Designer の手順に操作と保存の違いを記載する。
- CMake で GameApp、LauncherTests、ToyLuaTests、StudioTests、GearTests、LuaActionScan、
  BehaviorProjectTests と関連 Smoke をビルドし、CTest、翻訳監査、Action 解析を実行する。
  Xcode でも既存スキームをビルドする。
- GL / VK で DesignerPreviewSmoke、AssetDesignerSmoke、OverlaySmoke を確認する。
  両画面で日本語入力、補完、エラー行移動、スクロール、倍率変更、リサイズ、再起動後の保存内容を確認する。
  macOS の Cmd と Windows / Linux の Ctrl、異なる DPI の実機確認は実施範囲を記録する。
- 既存 JSON・Lua に差分がなく、通常のゲーム実行と UI 非依存の解析が維持されていることを確認する。

## 第9段階の確認記録

- macOS で CMake の通常構成と `TOY_BUILD_STUDIO=OFF` の GameApp、Xcode の ToyLibStudio Debug をビルドした。
- 関連 CTest 19 件が成功。GearConfigTests は既存の一時フォルダ `StudioInit_0` と衝突したため、
  新しい TMPDIR を指定して全19件を再実行した。翻訳監査と LuaActionScan を使う BehaviorInventory も含む。
- GL と VK で DesignerPreviewSmoke、AssetDesignerSmoke、OverlaySmoke、ToyLuaPreviewSmoke が成功。
  AssetDesigner と Overlay は専用ウィンドウと埋め込みの両方を実行した。
- ToyLua のソフトウェア描画で 820×640、1280×800、1920×1080 にリサイズし、本文領域の拡張を確認。
  一時 Workspace で UTF-8 の日本語入力、自動保存、プレビュー用の中断・復帰、再生成後の再読込を確認した。
- Cmd と Ctrl は ImGui の入力イベントで検証した。Windows / Linux 実機、異なる DPI のモニター間移動、
  両画面での OS の日本語 IME 変換と候補位置の目視確認は未実施。

## 第10段階　入力履歴・補完・描画の見直し

1. 本文は開いている文書ごとに編集前後のテキストと選択位置を記録する。履歴は最大256状態、本文合計16 MiBを目安に古いものから破棄し、大きな編集でも直前の1回は取り消せるようにする。
2. 検索欄の履歴を本文から分離する。文書を開き直すと本文の履歴も初期化する。
3. 字句解析で終端が確定した引用符とエスケープした引用符を区別する。
4. コメント・文字列内に入力された閉じ括弧を保持する。
5. Action 解析とメソッド補完は独立した識別子の ctx を対象にする。動的な参照の明示には従来どおり `-- @action ID` を使う。
6. ToyKit の BehaviorContext の登録表から Lua バインド、API 注釈、補完用メタデータを生成する。
7. 括弧の対応を本文変更時に索引化し、候補を本文や外部データの変更時に再生成する。
8. 入力コールバック、編集操作、描画、診断を分割する。キー状態の直接変更を廃止し、ImGui 内部の描画状態へのアクセスは GearUI 実装内に限定する。
