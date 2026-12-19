# Lua Behavior の振り返りと次の開発計画

基準は Phase 8.7 の `ad7b1469`。[Phase 9.0 の検証記録](behavior-workflow-check.md)に自動テストの結果と画面での残確認をまとめた。Phase 9.1 で [API の利用範囲と技名の検証](lua-behavior.md) を実装した。Phase 9.2 で [テストの状態表示と停止・Step](designers/character.md) を共通化した。Phase 9.3 で共有モジュールの編集と復旧に対応した。Phase 10 で [StarRelay の師匠](../../Game/StarRelay/README.md) に固有の行動、条件、Lua API を追加し、ゲーム切り替えを検証した。Phase 11 で OniTaiji の Cactoro と Ninja を状態機械に移行し、[旧形式との共存](behavior-workflow-check.md)を確認した。Phase 12 で [Field の個体数別計測と配布検査](behavior-workflow-check.md)を追加した。最初の目標だった「Studio でキャラクターの行動を作り、ゲームで使う」は NPC と Player で一巡した。次の目標は、ゲーム側が公開した機能を、作者が C++ を読まずに選び、試し、失敗の原因まで追えること。

## Agent、ステートマシン、Behavior の関係

**Agent が個体を所有し、ステートマシンが現在の状態を選び、選ばれた Behavior がその状態の動作を実行する。** Toby 一体の実行時の構造を示す。

```text
Scene
 └─ Agent<Character>                     個体。シーンが入力と更新を渡す
     ├─ Character                       身体、位置、HP、当たり判定、ロック対象
     └─ AgentStates                     状態ごとの行動、遷移規則、予約、履歴
         ├─ AgentContext                身体への参照、基準位置、共有対象、会話フラグ
         │   └─ 常駐更新 → PlayerCombat  MP、詠唱、待ち時間、通知、発射済みの魔法
         └─ Machine
             ├─ KitStateMachine<size_t> 現在の状態、滞在時間、入退場
             └─ 状態ごとの IBehavior    その時点で動くのは一つ
                 ├─ Field    → OniTaiji.Field → C++ の入力処理
                 ├─ Battle   → LuaBehavior → PlayerBattle.lua
                 ├─ Dialogue → ToyKit.Inactive
                 └─ Dead     → ToyKit.Inactive
```

- [Agent](../../ToyKit/include/KitBehavior/Agent.h) は Body と AgentStates を所有する。状態を変えても Body、カメラ、HP はそのまま。シーンは PlayerCombat の弱参照と本体から HP・MP・待ち時間を読み、HUD に渡す。
- [AgentStates](../../ToyKit/src/KitBehavior/AgentStates.cpp) は「いつ、どこへ遷移するか」を判定する。内部の [KitStateMachine](../../ToyKit/include/KitCore/KitStateMachine.h) は遷移の確定、時計、コールバックの実行を担当する。単一行動の v9 は論理上 Default 一つで、外側の Machine を作らない。
- [IBehavior](../../ToyKit/include/KitBehavior/IBehavior.h) は「その状態で何をするか」を表す。C++ と Lua は同じ入退場の規約に従う。各状態が自分のインスタンスを持ち、同じ Lua ファイルを使っても `self` は別。通常の再入場では前の値が残る。再読み込みでは作り直す。
- [CompositeBehavior](../../ToyKit/include/KitBehavior/CompositeBehavior.h) は独自に内側のステートマシンを持てる。例えば外側の Roam が Wander を選び、Wander の中で待機と歩行が切り替わる。Designer の States で編集するのは外側の一層。
- Toby の Dialogue と Dead は入力を受け付けない状態。会話の進行はシーン、死亡モーションと詠唱取消は PlayerCombat が担当する。状態の数だけ戦闘処理を作る必要はない。

### 一回の切替を追う

1. [Toby.json](../../Game/OniTaiji/Studio/Characters/Toby.json) を読み、ゲームと Role に対応する [CharacterStateRegistry](../../ToyKit/include/KitCharacter/NPCRegistry.h) で行動・条件の ID を解決する。AgentStateBuilder は組み立て時に使う。個体初期化後に Field に入る。
2. 通常の入力は現在の状態だけが受け取る。Field で対象をロックすると、更新の末尾に Battle が予約される。次の更新開始時に条件を再確認し、解除済みなら予約を取り消す。
3. 遷移先の準備に成功したら Field の OnExit、Battle の初回だけ OnStart、毎回 OnEnter、OnUpdate の順に呼ぶ。切替前の入力は再送しない。状態の更新後、Agent が常駐処理を一度だけ進める。
4. Battle の [PlayerBattle.lua](../../Game/OniTaiji/Assets/Scripts/PlayerBattle.lua) は入力から技名を返す。[PlayerCombat](../../Game/OniTaiji/Actors/OnitaijiPlayer.cpp) が残量と待ち時間を検査し、発動通知に合わせて実行する。常駐する Player.lua と状態の Lua は別の実行環境。
5. 通常の優先順は必須条件 → 強制切替 → 全状態共通条件 → 明示要求 → 状態別条件。Toby は死亡が最優先。会話開始時は決定入力を消費し、入退場だけを即時適用する。会話終了時は直前の状態に戻り、死亡していれば Dead を優先する。

## Phase 1〜8 で得たもの

| 段階 | 実装したこと | 次に残った課題 |
|---|---|---|
| 1 | Lua 5.5.1 を同梱。読み込み、保護呼び出し、命令数制限を導入 | 個体数と状態数を増やしたときのメモリと時間を測る |
| 2〜2.6 | OniTaiji の入力、技の設定、イベント応答、演出を Lua で記述。require で分割 | 技名や呼び出せるタイミングがゲーム側のコードにも散らばる |
| 3〜4 | NPC の作成、編集、テスト、ログ、self、停止、ステップ実行 | Player と NPC で使える検証機能に差がある |
| 5〜6 | 色分け、構文検査、テンプレート、自動再読み込み、個体別の数値設定 | ファイル共有、数値の宣言、再読み込み時の影響範囲を把握しづらい |
| 7 | 標準 API とゲーム API の登録、Studio のリファレンス、ゲーム固有処理の分離 | API の掲載範囲と各 Lua 環境で実際に使える範囲を一致させる |
| 8〜8.7 | NPC と Player の状態構成、v9/v10、C++ 出力、常駐戦闘、HUD、会話・死亡の割込み | Enemy・Companion は既存経路。複数状態を使う別ゲームでの検証も残る |

Phase 8.7 の確認範囲は CMake・Xcode、CTest 31 件、OpenGL・Vulkan の [GameplaySmoke](../../tests/Smoke/GameplaySmoke.cpp)。ImGui の描画とデータの往復を含む。実際の Designer で新規作成から保存、再起動、本編操作までを手動で通す作業は残っている。

## 次のフェーズ案

### Phase 9　登録情報だけで書いて試せるようにする

| 順番 | 作業 | 完了条件 |
|---|---|---|
| 9.0 制作手順の確認 | Toby のコピーと NPC 一体を作り、編集、保存、再起動、配置、本編テストを実施。別ゲームに切り替えた場合も確認 | 手順と結果を記録し、設定消失・起動不能・誤表示の再現を回帰テストにする |
| 9.1 API の利用範囲 | NPC、Player 入力、戦闘通知ごとに利用できる API、引数、返せる技名、呼び出し時点を登録。実行環境と API Reference で同じ情報を使う | Battle の onInput で選べる技名と入力関数が分かる。通知専用の fireBall を入力用として案内しない。未登録の技名はファイル名と状態名付きで診断する |
| 9.2 テスト画面の共通化 | NPC と Player の状態表示・ログ・再読み込みを共通化。Player の停止・Step で入力、状態、常駐処理をどこまで進めるかを定義 | 同じ入力で本編とテストの遷移・消費回数が一致。停止中に MP や待ち時間が進まず、Step で入力が二重適用されない |
| 9.3 編集と復旧 | 共有ファイルと require 先の影響範囲、未保存の変更、再読み込み失敗時に動いている版を表示。構造変更と値変更を区別 | 壊れた共有モジュールを修正し、他状態の設定や履歴を失わず復旧できる。取り消せない外部作用は明示する |

最初の題材は **Toby の Battle に一つの技を追加する作業**。必要な C++ 機能をゲーム側が登録した後、作者が Studio だけで API を発見し、技を選び、消費と発動を確認できるかで判断する。

### Phase 10 以降

| 段階 | 目的と順序 | 完了条件 |
|---|---|---|
| 10　ゲームをまたぐ検証 | 別ゲームで固有の C++ 行動・条件・Lua API を一つずつ登録。登録漏れ、ゲーム切替、プレビューに必要なサービスを検査 | ToyKit と Designer を変更せずに追加でき、他ゲームに登録が混ざらない |
| 11　Enemy と Companion | まず敵一体で巡回・追跡・帰還を外側の状態と既存 AI の内側の手順に整理。次に味方の追従と戦闘を扱う | 標的消失、被弾、死亡、再出現で二重更新がない。既存 v9 の敵と味方も同じシーンで動く |
| 12　性能と配布 | 実際のシーンで Lua 環境数、生成時間、フレーム時間、メモリ、再読み込みコストを計測。配布物のスクリプト依存と開発機能の無効化を検査 | 基準機・個体数別の測定結果を残し、配布ビルドで必要な Lua 一式が揃い、開発時の監視が走らない |

性能の基準値は Phase 9.0 から記録する。ノードグラフ、任意の Lua 遷移条件、階層化、実行中の状態のセーブは、具体的な制作上の支障が出た時点で個別に判断する。

関連資料は [Phase 8 設計と実装](agent-state-design.md)、[Character Designer の操作](designers/character.md)、[Lua API 登録](lua-behavior.md) を参照。
