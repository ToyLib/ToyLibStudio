# プロジェクトの整合性検証を ToyKit に集約する計画

目的は、Gear を起動せずにイベントと共有行動定義の保存条件を再現できるようにすること。

1. イベントの編集状態、外部変更検出、参照走査、保存判定を KitStudio に移す。Gear は参照先への移動と表示を担当する。走査が不完全な場合も既存定義を保持した追加は許可する。
2. 行動定義と利用キャラクターの索引、C++ 定義の保護、競合判定、イベント・スクリプト・キャラクターとの整合性検証を KitStudio に移す。Gear は編集操作とエラー表示を担当する。
3. 公開 API とビルド定義を更新し、ToyKit 単体で不正な保存を拒否して元ファイルが保たれることを検証する。関連する Designer と既存テストも確認する。

JSON 形式は維持する。ToyLib のマウント仕様は変更対象外とする。

## 移管後の API

- イベントは `toy::kit::EventCatalog` をプロジェクト単位で保持する。`Open()` の後に `Definitions()` を編集し、`Save()` で参照を再走査する。別画面や保存処理には `Refresh()` が返す保存済みのレジストリを渡す。C++ と Lua の参照走査はリテラルと同一ファイル内の一部の定数が対象で、動的に組み立てる名前は検出できない。
- 共有グラフは `toy::kit::runtime::BehaviorIndex` の `Refresh(paths, events)` で読み込む。編集したコピーを `Save(paths, events, graph, overwrite)` に渡す。上書き時には編集前の索引を維持し、外部変更との比較に使う。
- 個別編集には `toy::kit::runtime::BehaviorDraft` を使う。Lua の追加、複製、依存アクションの抽出、キャラクターとの一括保存を扱う。入力中の検証には `ValidateBehaviorDraft` を使う。保存時の `BehaviorSaveError::reason` に応じて Gear が表示文を選ぶ。
- Lua の字句解析は GearUI と ToyKit が共用するため ToyLib の `toy::lua::LuaTokens` に置く。アクションの抽出は ToyKit の `ScanActions`、補完候補の生成と色分けは Gear が担当する。
