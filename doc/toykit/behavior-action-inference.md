# Phase 14.8　Lua から使用する Action を抽出する

Behavior Designer で書く Lua を依存情報の原本とする。Action の登録は C++、
直接呼び出す ID は `requiredActions` に保存する。`ctx:requestSlot("attack")` のような呼び出しはスロット名として別に抽出し、宣言の `actionSlots` と照合する。スロット名には文字列リテラルを使う。実際に装備する ID は State の `actionBindings` と既定値から決まる。
Kit の原本や C++ の定義は書き換えない。

## 14.8.1　解析

既存の LuaSource と補完用 ActionLiterals の字句情報を共有する。コードを実行せず、
:request の第1引数が普通の一重・二重引用符の文字列なら ID を抽出する。
空白、コメント、改行を許し、出現順で重複を除く。コメントや文字列の中の呼び出しは無視する。
変数・連結式・エスケープ等は推測せず行番号で警告する。動的な候補や別モジュールの依存は
Lua に専用の行コメントを候補ごとに記述して補足できる。

```lua
-- @action ToyKit.Idle
ctx:request(actionName)
```

## 14.8.2　編集・保存

新規作成時のチェック一覧を撤去。コード編集中に抽出結果と未登録・未装備を表示し、
下書きの Play と保存で同じ依存を検証する。装備を勝手に追加しない。
動的指定に対して補足がない場合は保存前に知らせる。候補の網羅性は作者が確認する。

作成・変換・複製・編集した Lua の宣言を同期し、使わなくなった ID も外す。
既存の宣言では他の JSON 項目を保持し、外部変更との競合と保存失敗時の復元を扱う。
共有・旧形式は専用コピーに分離する。未編集ファイルの一括移行は行わない。

## 14.8.3　検証とガイド

字句解析、追加・削除、動的指定、下書き、再読込、保存失敗と競合をテストする。
CMake・Xcode Debug、CTest、OpenGL / Vulkan のプレビューと保存・再起動を確認する。

### 実装と検証結果

動的な request を検出したファイルでは、候補の記述漏れを防ぐため、補足が一つもない場合に保存を止める。補足後も行番号を表示する。
Onitaiji の専用 Lua 10 本で抽出結果と既存宣言の一致を確認した。
既存 JSON の更新・削除、未装備、外部変更、グラフ保存失敗時の Lua と JSON の復元を自動テストした。
macOS arm64 の CMake と Xcode Debug、CTest 36 件、GL / Vulkan の StarRelaySmoke、
GameplaySmoke、OverlaySmoke、character_workflow.py が成功した。
