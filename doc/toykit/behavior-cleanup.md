# Phase 14.10　v12 への一本化

旧 v9 / v10 の入出力と移行 UI は撤去し、非対応のファイルは保存前に診断する。
リポジトリ内の StarRelay 2 体、OniTaiji 8 体はすべて v12。
外部で旧 API を使用するプロジェクトは StateGraph と CharacterRuntime に切り替える必要がある。

| 参照調査 | 方針と確認項目 |
|---|---|
| CreateLuaBehavior はテスト 2 箇所のみ | BehaviorDraft の追加・保存・自動抽出に置換 |
| Character Designer の旧フォーム、StatePanel、BehaviorTest、PlayerTest | RuntimePreview で対象指定、Pause / Step、遷移、Lua 編集を確認。旧専用経路を削除 |
| CharacterWorkflow は TrialGuide と TrialFollower を旧形式で生成 | v12 に置換し、別プロセスで保存・再読込と本編生成を確認。負荷計測用データも移行 |
| PrologueScene は演者にも MakeAgent を使用 | AI を動かさず本体と対象ハンドルを維持する。Field の自動生成は通常の Runtime に統一 |
| SceneCharacters、CharacterFactory、Companion、Player に旧生成分岐 | Player・NPC・Enemy・Companion の生成、索敵、再出現を検証 |
| v9 / v10 の Machine、Routine と Lua 専用の検証 | v12 のエラー、プレイヤー制約、State 遷移、スクリプトの分離と再読込を検証 |

キット単独の汎用機能はキャラクターの旧仕様と区別する。登録 ID 経由の呼び出しや
プロジェクト外から利用できる公開機能は、旧形式の専用経路かを確認してから扱う。
