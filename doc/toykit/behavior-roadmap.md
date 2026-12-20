# Lua Behavior の振り返りと次の開発計画

**現在地は Phase 16.10。** [登録の手順](#phase-167の登録手順)を参照。Phase 17 以降は提案。Phase 14.9 以前の節は当時の設計判断を残した記録で、現行の操作は[制作手順](designers/character.md)を参照する。

## Phase 16.4 時点の振り返り

StarRelay で試した「ゲームが C++ で技を登録し、制作者が状態ごとに組み合わせる」手順を、OniTaiji の Player・NPC・Enemy・Companion でも使えるようになった。次に確かめたいのは、実際のゲームで期待した行動が起きなかったときに、どの設定やコードを見直せばよいかを制作者が自分で判断できるかどうか。

### 何をどこで決めるか

| 制作者の問い | 編集場所 | 実行時の担当 |
|---|---|---|
| この個体はどれだけのダメージを与えるか | Character Designer の Attributes | Character が HP・攻撃判定・ノックバックなどの基礎値を持つ |
| 誰を対象にするか | Behavior Designer の Agent | StateGraph の agent 設定で検知距離、選択方針、切替間隔を決める |
| いつ戦闘に入り、会話後にどこへ戻るか | Graph または Inspector の Transitions | RuleBasedAgent が条件を評価し、CharacterStateMachine が現在状態・経過時間・復帰先を管理する |
| どの距離で攻撃し、いつ追跡をやめるか | Inspector の State parameters | 状態ごとの設定を解決し、Behavior と Action、センサーに反映する |
| 戦闘中に次に何をするか | Inspector で Preset・C++・Lua を選択し、Lua は Code で編集 | Behavior が入力・観測値・設定を基に Action を要求する |
| 技は実行できるか、どの時点で効果が出るか | ToyKit またはゲームの C++ Action | ActionController が競合と寿命を管理し、技が消費・発動を処理する |

例えば [Ninja](../../Game/OniTaiji/Studio/StateGraphs/Ninja.json) の Follow → Battle はグラフの遷移。戦闘中に HP が減ったときに後退しやすくする判断は [Battle の Lua](../../Game/OniTaiji/Studio/Scripts/Behaviors/Ninja_Battle.lua) にある。追跡・後退・横移動はこの Behavior 内の短い動作で、それぞれを独立した State にする必要はない。

### 実装の到達点

- **Phase 1〜12.5**　Lua 実行、API 登録、状態遷移の試作を経て、Agent・StateMachine・Behavior・Action を分離。StarRelay を新構成の最初の実例にした。
- **Phase 13〜14.10**　C++ と Lua から同じ登録済み Action を要求できる。標準プリセットを用意し、[必要な Action の抽出](behavior-action-inference.md)と[自動装備](behavior-auto-equip.md)で二重入力を減らした。動的に組み立てた ID は静的解析だけでは確定できない。
- **Phase 15**　依存診断、配布対象の列挙、単体配布を整備。Designer の API 一覧に載ることと、ゲーム固有サービスを使って実行できることは別々に検証する。
- **Phase 16.0〜16.2**　生成・描画・Actor 更新・床候補を最適化し、性能表示を F3 に集約。[床候補の比較](character-benchmark.md)では戦闘 128 体の Actor 中央値が 0.735 → 0.480 ms。戦闘 16 体では 0.045 → 0.047 ms で、少数時の改善は未確認。各条件 1 プロセスの結果であり、実ステージでの再測定が必要。
- **Phase 16.3〜16.4**　[Inspector・Graph・Code](behavior-designer-redesign.md) で選択と下書きを共有。能力・対象選択・状態の調整値を分けた。Character の JSON・C++ 出力タブを撤去し、通常の JSON 保存と C++ 登録は維持した。
- **16.8 後の整理**　[Toby の割り当て](../../Game/OniTaiji/src/Toby.cpp)は Field、Battle ともに C++。両方とも同じ Behavior ID で実装を切り替えられる。[C++](../../Game/OniTaiji/src/TobyBehavior.cpp) と [Lua](../../Game/OniTaiji/Studio/Scripts/Behaviors/Toby_Battle.lua) が入力を判断し、[技とリソース](../../Game/OniTaiji/src/Toby.cpp)は C++ に集約した。ゲーム固有の宣言と Lua は Studio/Scripts/Behaviors に同名で置き、グラフからは JSON 内の ID で参照する。

### 次のフェーズ案

最優先は実ゲームでの読み取り専用の確認。Designer にゲーム固有の実装をリンクする必要はない。まず一体で判断の流れを追い、記録の形式が固まってから実装間の比較や再読込に進む。

| Phase | 範囲 | 完了の判断 |
|---|---|---|
| 17.0 個体の確認 | 既存のゲーム内デバッグ UI から対象を一体選択。個体 ID、対象、現在 State、経過時間、直近の遷移理由、Behavior ID と実装種別を表示 | Toby の Field → Battle、Ninja の Follow → Battle を追える。死亡・再生成・シーン切替で古い個体を参照しない |
| 17.1 行動の履歴 | 選択個体の遷移と Action の要求・受理・拒否・中断・完了を時系列に並べる。同じ要求の連続はまとめる | 攻撃中の競合、魔法の再使用待ち、被弾による中断を区別できる。理由を取得できない場合は推測せず未取得と示す |
| 17.2 設定値の確認 | 判断時の設定値と観測値を並べ、編集先を示す | Ninja の追従開始・停止・合流・離脱距離と実距離、敵の攻撃距離と実際の間合いの違いを説明できる |
| 17.3 C++・Lua の比較 | 既存の GameplaySmoke による Field・Battle の入力要求順の比較を、実際の技の発動と中断の比較に広げる | 同時押し、ロック解除、MP 不足、被弾、死亡で最初の差が分かる。MP・待ち時間・HUD 反映も照合する |
| 18.0 ゲーム内での再試行 | 開発時に選択した一体だけ、保存済み Lua の再読込を試す。まず状態への再入場時に限定 | 構文エラーや依存不備で現行動作を失わず、修正後に再試行できる。進行中の技と Lua の self をどう扱うか仕様化する |

**17.0 の実装境界**　[CharacterRuntime](../../ToyKit/include/KitCharacter/CharacterRuntime.h) の Machine() と Reason() を起点に、表示に必要な値だけをコピーする。17.1 では ActionController の Active()・History() を再利用し、開始前の拒否理由は Request の結果から補う。記録件数に上限を設け、非表示時は履歴収集を止める。F3 は性能専用のまま維持し、別ウィンドウを開くことを確認の前提にしない。

### 並行して追う課題

- **制作と配布**　外部編集での片方だけの改名、ID 重複、動的 Action 指定に対する診断を、保存時と配布時で比較する。旧 API の ShyNPC.lua と Watch.lua は教材としての参照先を確認してから移設を判断する。
- **性能**　F3・F4 を閉じた状態で実ステージを複数回計測し、少数戦闘と多数戦闘の中央値・p95・Lua VM 数を比較する。17 の記録機能のオン・オフも比較対象にする。
- **配布環境**　macOS のローカル単体起動と公開配布を区別する。署名・公証・ライセンス確認、Windows / Linux の依存ライブラリ同梱は配布先に応じて別途計画する。

## Phase 14.9 時点の振り返り

### 実行時の責務

| 担当 | 決めること | Ninja の例 |
|---|---|---|
| RuleBasedAgent | 観測値と現在の State から、条件に合う遷移を要求する | Follow 中に Attacked が成立すると Battle を要求 |
| CharacterStateMachine | 現在の State、経過時間、復帰先を管理し、Change / Push / Pop / Reset を適用する | Battle へ切り替え、死亡時は Dead に Reset |
| Behavior | その State で入力や状況に応じて Action を選ぶ。C++ と Lua で共通の実行規約を使う | Follow は標準プリセット、Battle は専用 Lua、Dead は C++ の Inactive |
| ActionController | 登録された動作の開始・継続・競合・中断を管理する | Battle で Chase、Melee、Retreat などを実行 |
| CharacterRuntime | 観測・外部要求・遷移・Behavior 更新をつなぎ、個体ごとの実行状態を保持する | Agent の Reset を優先し、それ以外では保留中の外部要求を優先 |

[実行順](../../ToyKit/src/KitCharacter/CharacterRuntime.cpp)、
[Ninja の遷移](../../Game/OniTaiji/Studio/StateGraphs/Ninja.json)、
[戦闘判断](../../Game/OniTaiji/Studio/Scripts/Behaviors/Ninja_Battle.lua)を一緒に読むと責務を追える。
剣の一撃は Action、戦闘中に回復を優先する判断は Behavior、戦闘から離脱して復帰先を変える判断は遷移規則に置く。

### 制作時に変わったこと

- **12.5〜13.7**　StarRelay で State と Behavior を分離し、Kit とゲームの C++ Action を共通登録。Lua の補完・API 参照・実行履歴まで接続した。
- **14.0〜14.2**　OniTaiji の Toby は C++ のまま整理。NPC、Enemy、Companion も同じ実行経路に移した。全員を Lua 化する必要はない。
- **14.5〜14.7**　プリセットによる設定だけで始め、必要なら専用 Lua に変換できる。独立した Behavior Designer で下書きを編集し、親の 3D ビューで試せる。
- **14.8〜14.9**　Lua の直接呼び出しから requiredActions を生成し、全 State の依存を自動装備する。呼び出し権限は State ごとに限定する。Character JSON の actions と手動装備は廃止した。

**検証済みの範囲**　14.9 時点で macOS arm64 の CMake、Xcode Debug、CTest 36 件、GL / Vulkan の両ゲーム・ウィンドウ・保存再起動テスト、配布ファイル照合が成功した。これは開発環境での結果。単体配布と多数キャラクター時の性能は次段階で検証する。

### 残る課題と優先順位

1. **依存情報のずれ**　Designer で編集した Lua は保存時に同期する。外部で変更した Lua、動的な ID、間接呼び出し、C++ の宣言漏れは別途検証が必要。動的指定の補足が一つあっても網羅性は保証できない。
2. **配布の再現性**　現在の一覧は直接依存が中心。未割り当ての宣言も読み込む。14.9 検証時はビルド先に移行前の JSON が残り、再コピーで解消した。ソースの存在に依存しない起動確認が必要。
3. **プレビューの境界**　未リンクのゲーム実装やシーン固有サービスは Designer で完全には試せない。Action 依存の変更は Stop → Play が必要。アプリ終了で下書きは失われる。子ウィンドウ生成失敗、右クリック、複製確認の手動確認も残る。
4. **保守と負荷**　旧 v9 / v10 の読み書きとテスト経路が残る。利用先を確認してから移行・撤去を判断する。Phase 12 の計測値は現行版の性能を示さない。

## Phase 12 時点の Agent、ステートマシン、Behavior の関係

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
                 ├─ Field    → OniTaiji.Toby.Field → C++ の入力処理
                 ├─ Battle   → LuaBehavior → PlayerBattle.lua
                 ├─ Dialogue → ToyKit.Inactive
                 └─ Dead     → ToyKit.Inactive
```

- [Agent](../../ToyKit/include/KitBehavior/Agent.h) は Body と AgentStates を所有する。状態を変えても Body、カメラ、HP はそのまま。シーンは PlayerCombat の弱参照と本体から HP・MP・待ち時間を読み、HUD に渡す。
- [AgentStates](../../ToyKit/src/KitBehavior/AgentStates.cpp) は「いつ、どこへ遷移するか」を判定する。内部の [KitStateMachine](../../ToyKit/include/KitCore/KitStateMachine.h) は遷移の確定、時計、コールバックの実行を担当する。単一行動の v9 は論理上 Default 一つで、外側の Machine を作らない。
- [IBehavior](../../ToyKit/include/KitBehavior/IBehavior.h) は「その状態で何をするか」を表す。C++ と Lua は同じ入退場の規約に従う。各状態が自分のインスタンスを持ち、同じ Lua ファイルを使っても `self` は別。通常の再入場では前の値が残る。再読み込みでは作り直す。
- [CompositeBehavior](../../ToyKit/include/KitBehavior/CompositeBehavior.h) は独自に内側のステートマシンを持てる。例えば外側の Roam が Wander を選び、Wander の中で待機と歩行が切り替わる。Designer の States で編集するのは外側の一層。
- Toby の Dialogue と Dead は入力を受け付けない状態。会話の進行はシーン、死亡モーションと詠唱取消は PlayerCombat が担当する。状態の数だけ戦闘処理を作る必要はない。

### State・Behavior・Action の命名規約（Phase 12 当時）

| 用語 | 責務と粒度 | 名前の付け方 |
|---|---|---|
| State | 行動方針を独立して切り替える状況。開始状態、遷移元・遷移先として選ぶ | Designer の状態名は `Field`、`Battle`、`Dead`。C++ の状態値の型は `CombatState` など |
| Behavior | 入力、センサー、身体の状態、イベントから、どの動作をいつ使うか決める。単一の動作に委ねる方針も含む | `IBehavior` 実装は `〜Behavior`。例は `IdleBehavior`、`FollowLeaderBehavior`、`LuaBehavior` |
| Action | 方針から選ばれた動作を開始・更新・終了する。待機や追従のように中断まで続く動作も含む | `IAction` 実装は `〜Action`。例は `IdleAction`、`FollowLeaderAction`、`AttackAction` |

例えば「戦闘中」は State、「入力に従って攻撃する」「距離を見て攻撃する」は Behavior、「剣を振る」は Action。入力やセンサーは判断材料で、起動のきっかけが違っても動作の名前は同じにする。Player と AI が共通の攻撃実装を呼ぶ仕組みは今後の設計対象。

`Battle`（状態名）→ `ToyKit.Combat`（登録 ID）→ `BattleBehavior`（外側の行動）→ `CombatBehavior`（戦闘 AI）→ `AttackAction`（攻撃）という対応になる。内部の `CombatState` は戦闘 AI が次の動作を選ぶための状態値。外側から個別に切り替える必要が生じたときに Designer の State への切り出しを検討する。

クラス名の整理では保存済みの状態名、登録 ID、Lua の関数名を維持する。コード上の登録先は `behaviors`、動作の集合は `actions` と呼び分ける。

### 一回の切替を追う

1. [Toby.json](../../Game/OniTaiji/Studio/Characters/Toby.json) を読み、ゲームと Role に対応する `CharacterStateRegistry`（撤去済み） で行動・条件の ID を解決する。AgentStateBuilder は組み立て時に使う。個体初期化後に Field に入る。
2. 通常の入力は現在の状態だけが受け取る。Field で対象をロックすると、更新の末尾に Battle が予約される。次の更新開始時に条件を再確認し、解除済みなら予約を取り消す。
3. 遷移先の準備に成功したら Field の OnExit、Battle の初回だけ OnStart、毎回 OnEnter、OnUpdate の順に呼ぶ。切替前の入力は再送しない。状態の更新後、Agent が常駐処理を一度だけ進める。
4. Battle の 旧 `PlayerBattle.lua` は入力から技名を返す。[PlayerCombat](../../Game/OniTaiji/src/Toby.cpp) が残量と待ち時間を検査し、発動通知に合わせて実行する。常駐する Player.lua と状態の Lua は別の実行環境。
5. 通常の優先順は必須条件 → 強制切替 → 全状態共通条件 → 明示要求 → 状態別条件。Toby は死亡が最優先。会話開始時は決定入力を消費し、入退場だけを即時適用する。会話終了時は直前の状態に戻り、死亡していれば Dead を優先する。

## Phase 1〜8 で得たもの

| 段階 | 実装したこと | 各段階の終了時に残った課題 |
|---|---|---|
| 1 | Lua 5.5.1 を同梱。読み込み、保護呼び出し、命令数制限を導入 | 個体数と状態数を増やしたときのメモリと時間を測る |
| 2〜2.6 | OniTaiji の入力、技の設定、イベント応答、演出を Lua で記述。require で分割 | 技名や呼び出せるタイミングがゲーム側のコードにも散らばる |
| 3〜4 | NPC の作成、編集、テスト、ログ、self、停止、ステップ実行 | Player と NPC で使える検証機能に差がある |
| 5〜6 | 色分け、構文検査、テンプレート、自動再読み込み、個体別の数値設定 | ファイル共有、数値の宣言、再読み込み時の影響範囲を把握しづらい |
| 7 | 標準 API とゲーム API の登録、Studio のリファレンス、ゲーム固有処理の分離 | API の掲載範囲と各 Lua 環境で実際に使える範囲を一致させる |
| 8〜8.7 | NPC と Player の状態構成、v9/v10、C++ 出力、常駐戦闘、HUD、会話・死亡の割込み | Enemy・Companion は既存経路。複数状態を使う別ゲームでの検証も残る |

Phase 8.7 の確認範囲は CMake・Xcode、CTest 31 件、OpenGL・Vulkan の [GameplaySmoke](../../tests/Smoke/GameplaySmoke.cpp)。ImGui の描画とデータの往復を含む。実際の Designer で新規作成から保存、再起動、本編操作までを手動で通す作業は残っている。

## Phase 9〜12 の実装範囲と検証目標

### Phase 9　登録情報だけで書いて試せるようにする

| 順番 | 作業 | 完了条件 |
|---|---|---|
| 9.0 制作手順の確認 | Toby のコピーと NPC 一体を作り、編集、保存、再起動、配置、本編テストを実施。別ゲームに切り替えた場合も確認 | 手順と結果を記録し、設定消失・起動不能・誤表示の再現を回帰テストにする |
| 9.1 API の利用範囲 | NPC、Player 入力、戦闘通知ごとに利用できる API、引数、返せる技名、呼び出し時点を登録。実行環境と API Reference で同じ情報を使う | Battle の onInput で選べる技名と入力関数が分かる。通知専用の fireBall を入力用として案内しない。未登録の技名はファイル名と状態名付きで診断する |
| 9.2 テスト画面の共通化 | NPC と Player の状態表示・ログ・再読み込みを共通化。Player の停止・Step で入力、状態、常駐処理をどこまで進めるかを定義 | 同じ入力で本編とテストの遷移・消費回数が一致。停止中に MP や待ち時間が進まず、Step で入力が二重適用されない |
| 9.3 編集と復旧 | 共有ファイルと require 先の影響範囲、未保存の変更、再読み込み失敗時に動いている版を表示。構造変更と値変更を区別 | 壊れた共有モジュールを修正し、他状態の設定や履歴を失わず復旧できる。取り消せない外部作用は明示する |

最初の題材は **Toby の Battle に一つの技を追加する作業**。必要な C++ 機能をゲーム側が登録した後、作者が Studio だけで API を発見し、技を選び、消費と発動を確認できるかで判断する。

### Phase 10〜12

| 段階 | 目的と順序 | 完了条件 |
|---|---|---|
| 10　ゲームをまたぐ検証 | 別ゲームで固有の C++ 行動・条件・Lua API を一つずつ登録。登録漏れ、ゲーム切替、プレビューに必要なサービスを検査 | ToyKit と Designer を変更せずに追加でき、他ゲームに登録が混ざらない |
| 11　Enemy と Companion | まず敵一体で巡回・追跡・帰還を外側の状態と既存 AI の内側の手順に整理。次に味方の追従と戦闘を扱う | 標的消失、被弾、死亡、再出現で二重更新がない。既存 v9 の敵と味方も同じシーンで動く |
| 12　性能と配布 | 実際のシーンで Lua 環境数、生成時間、フレーム時間、メモリ、再読み込みコストを計測。配布物のスクリプト依存と開発機能の無効化を検査 | 基準機・個体数別の測定結果を残し、配布ビルドで必要な Lua 一式が揃い、開発時の監視が走らない |

## Phase 12 時点の評価

最初の題材だった OniTaiji の Player では、Field の C++ 操作と Battle の Lua 入力を一人のプレイヤーに載せられた。入力を切り替えても常駐する戦闘処理が HP・MP や技の進行を保持し、シーンが HUD に反映する。StarRelay ではゲーム固有の行動、条件、Lua への通知を登録できた。今後もゲーム固有の判断は各ゲーム側の登録に置く。

| Role と実例 | v10 でできること | 現在の境界 |
|---|---|---|
| NPC / Noriko の検証用コピー | 徘徊から Lua の Watch へ遷移。個体別の値を調整し、共有モジュールの修正後に再読み込み | 通常の NPC プレビューでは戦闘を再現しない |
| Player / Toby | 状態ごとの入力と常駐戦闘を分けてテスト | 入力用 API と戦闘通知用 API は利用時点が異なる |
| Enemy / Cactoro | Patrol → Battle → Return → Patrol | 標準の変換対象は戦闘設定付き Wander / OnSight。状態に指定できるのは C++ の行動 |
| Companion / Ninja | Follow と Battle を切り替え、離れすぎたら合流を優先 | 標準の変換対象は戦闘設定付き Idle / OnSight。Lua の直接指定は未対応 |

敵と味方では `外側の状態`（撤去済み）が巡回・追従・戦闘の切替を担い、Battle の内側で既存 AI が追跡、攻撃、離脱を進める。Agent の更新前に標的を選び、味方のリーダーと戦闘対象は別に保持する。死亡は被弾中でも必須遷移で処理する。この分担を次の Lua 対応でも維持する。

実測では追加 NPC 64 体で Lua 環境は計 65 個。更新時間の中央値は GL 4.35 ms、Vulkan 3.48 ms。描画込みのフレーム間隔はどちらも約 16.7 ms。Apple M4 Pro 上で Watch を動かした各条件 1 回の記録で、戦闘時の上限や Lua 単体の費用は分からない。環境の共有化は、個体ごとの self と再読み込みの独立性を維持でき、計測で効果を示せる段階で判断する。

## Phase 12.5　StarRelay から移行する

**Agent は State を選び、Behavior は Action を選ぶ。** Player、Enemy、NPC、Companion でこの構造を共通にする。[CharacterRuntime](../../ToyKit/include/KitCharacter/CharacterRuntime.h) が身体、RuleBasedAgent、CharacterStateMachine、状態別の Behavior と ActionController を所有する。シーンの所有インターフェース IAgent はまだ共有している。以下の戦闘・回復の例は Phase 14 の設計で、現時点の適用対象は StarRelay の 2 体。

### 判断の境界

| 層 | 判断・管理するもの | 戦闘中に HP が減った例 |
|---|---|---|
| Agent | 入力、センサー、Status、イベントから行動方針の変更を判断し、遷移を要求する | 戦闘を続けるか、安全な場所に退避して回復に専念するか |
| StateMachine | 現在の State、経過時間、割り込みの復帰先、Behavior の入退場を管理する | Battle を維持するか、Battle を退避して Recovery に入る |
| Behavior | 現在の方針のもとでどの動作をいつ実行するか選ぶ。C++ と Lua で同じ API を使う | Battle 中に Heal を一度使う。Recovery 中なら危険な間は逃げ、安全になったら Heal を使う |
| Action | C++ で実装し、開始条件、具体的な動作、終了と中断を扱う | Heal の消費 MP、詠唱、回復の適用と演出をゲーム側で実装する |

例えば HP 30% 未満で一度回復する場合は BattleBehavior が Heal を要求し、使えなければ通常の戦闘判断を続ける。戦闘を中断して 80% まで回復する場合は Agent が Recovery を選ぶ。復帰時に敵が消えていれば Agent が次の方針を再評価する。数値はゲーム側の例で、ToyKit の既定値にはしない。

### 遷移と割り込みの設計案

現行の Agent が持つ身体と実行環境の所有責任は CharacterRuntime に移す。Agent は状態選択だけを担当する。Designer の既存の遷移表は RuleBasedAgent の判断規則として扱う。Behavior は「見張りが終わった」などの事実を通知でき、次の State は Agent が選ぶ。既存の直接遷移要求はイベントと Agent の規則に置き換える。

- Change は現在の状態を終了し、次の状態に入る。通常の遷移履歴と割り込みからの復帰先は分ける。
- Push は現在の Behavior を OnSuspend で停止し、復帰先と経過時間を退避する。Pop は割り込みを終了し、直前の Behavior を OnResume で再開する。巡回の目的地や Lua の self を保持する。
- Reset は死亡などで退避中の状態も終了し、復帰先をすべて破棄する。必須遷移は通常の判断より優先する。中断した攻撃の判定や消費を復帰時に再発生させない。

### 現状の分岐

- [Player](../../Game/OniTaiji/src/Toby.cpp) は C++ / Lua の入力を 旧 `HandlePlayerInput` で扱い、移動などを実行しつつ技名を返す。PlayerCombat::Attack がロックオン、技の準備、詠唱の記録、PlayAttack、演出通知を担当する。
- [AI の AttackAction](../../ToyKit/src/KitCharacter/Behavior/CombatBehavior.cpp) は間合いを再確認して向きを変える。踏み込み時は PlayAttack、踏み込みなしではアニメーションと攻撃判定を直接操作する。後者はモーション全体で判定が開く。
- [IAction](../../ToyKit/include/KitBehavior/IAction.h) は CompositeBehavior 内の手順を表す。追跡や徘徊のような判断を含む手順と、一撃の実行が混在している。PlayerAction は技を表す列挙値で、IAction の実装ではない。

### 目標のクラス構成

```text
Agent → StateMachine → IBehavior（C++ / Lua）
                ├─ AgentContext から入力・標的・自身の状態を参照
                ├─ 必要なら IBehaviorStep で手順を組み立てる
                └─ ActionRequest → ActionController → AttackAction → Character
                                         ↓                         └─ CharacterCombat
                                    ActionResult
```

| 概念 | 型・改名候補 | 担当する判断 |
|---|---|---|
| StateMachine | CharacterStateMachine | 遷移要求の適用と復帰先の管理。単一行動も明示的な 1 状態で定義する |
| Behavior | IBehavior、LuaBehavior、CombatBehavior | 入力、視界、距離、イベントから行動を選ぶ。Role は所属・初期設定・利用可能な機能を与える |
| 内部手順 | 現 IAction → IBehaviorStep、ActionContext → BehaviorStepContext、CombatState → CombatStep | ChaseStep は追跡方向を決め、AttackStep は間合いを再確認して一撃を要求する。Designer に公開する状態と区別する |
| 要求 | ActionRequest、OniTaiji の PlayerAction → PlayerCommand | 技名、対象のハンドル、方向などを値で渡す。ゲーム固有の技名を ToyKit の列挙型に追加しない |
| 実行管理 | ActionController、ActionResult | キャラクターごとに一つ。動作可否・競合を判定し、開始、拒否理由、完了、中断を要求元に返す |
| 動作 | AttackAction、将来の MoveAction、JumpAction | 開始と後始末を担当。対象選択や入力の解釈を持たない。剣の違いはまずクリップと AttackTiming の設定で表す |

歩行・走行・ジャンプなどは ToyKit 標準の候補。剣技や回復魔法はゲーム側の C++ で登録する。NPC の待機や注視も同じ要求経路を通し、使える動作は個体の能力に応じて公開する。

Step は複合 Behavior だけが使う実装詳細。Lua からも単純な C++ Behavior からも直接 Action を要求できる。旧 IAction と AddAction に依存する実装を更新し、旧 API の互換層は設けない。

### 剣の一撃で決める実行規約

1. 入力はエッジを一度だけ取得し、AI は既存の索敵結果を参照する。死亡などの必須遷移を優先し、退出済みの Behavior からの未開始要求は破棄する。
2. Behavior が攻撃を選び、ゲーム側が技を実行設定に変換する。標的必須・空振り可能などの違いは技の設定に持たせる。要求の受け付け時点で対象と行動可否を再確認する。
3. ActionController は一撃を一度だけ開始する。開始失敗を返せるようにし、成功時だけ消費・待ち時間・開始通知を確定する。魔法固有の MP、発射済みの弾、HUD は各ゲームの常駐処理とシーンに残す。
4. 攻撃判定の時計は既存の CharacterCombat に集約する。踏み込みなしの判定期間も維持する。通常終了、被弾、死亡、状態離脱での中断方針を明示し、古い要求の終了通知で次の攻撃を消さない。

### 破壊的変更の範囲

- v9 の単一行動、v10 の埋め込み状態定義、相互変換 UI、旧ファクトリーの分岐を撤去する。リポジトリ内の使用中データ、生成コード、サンプル、テストを新形式に書き直す。旧ファイルは版とパスを示して読み込みを止め、上書きしない。既存のバックアップは対象外。
- 残す基準はゲームの操作感と結果。旧クラス名、Lua API、JSON の形には依存しない。旧仕様のテストはゲーム内で観察できる要件と新しい契約のテストに置き換える。
- [起動対象の選択](../../cmake/GenerateGameFactories.cmake)は現在、Game/ActiveGames.txt と全ツールを使う。[GameplaySmoke](../../CMakeLists.txt) も両ゲームを直接コンパイルする。移行専用のビルドディレクトリでゲーム・ツール・テストを選択できるようにする。通常の対象一覧を削って成功扱いにしない。全体ビルドが戻るまで変更は移行ブランチ内で進める。

### データの所有と参照（名称は仮）

| 保存先 | 定義するもの | 編集場所 |
|---|---|---|
| Studio/Characters/Toby.json | 身体、モデル、モーション対応、能力値、所属、センサー、使用可能な Action と設定、行動定義 ID、個体別の値 | Character Designer |
| Studio/StateGraphs/Courier.json | Agent の規則、開始状態、状態ごとの Behavior ID、条件・イベント、遷移操作、引数の既定値 | Behavior Designer |
| Studio/Scripts/Behaviors/*.lua | Lua で書く個々の Behavior の処理 | Behavior Designer のコード画面 |
| ゲームと ToyKit の C++ | Action、条件、標準 Behavior、ゲーム固有 API の実装と登録 | C++。Studio は登録情報から候補と説明を表示 |

1 キャラクターは 1 行動定義を参照し、1 状態に 1 Behavior を割り当てる。行動定義は複数キャラクターで共有可能。実行時の状態、復帰先、Lua の self、クールダウンは個体別に持つ。共有定義を読み込むときに必要な Action・センサー・モーションと個体の能力を照合する。役割だけで利用を制限しない。シーンの配置はキャラクター ID を参照する。

### 12.5 の実装順（各行をコミットの区切りとする）

| 順番 | 作業 | 完了条件 |
|---|---|---|
| 12.5.0 基準の固定 | [Studio 版 StarRelay](../../Game/StarRelay/README.md) 専用の起動・テスト構成を作る。StarRelayRaw は対象外。既存 Run の入力、星、トゲ、磁石、師匠の反応、HUD、時間切れを記録 | クリーンな構成で OniTaiji や編集中の Designer をリンクせずに GameApp と専用テストをビルドできる。通常構成もこの段階で確認 |
| 12.5.1 共通基盤 | CharacterRuntime、Agent、StateMachine、Behavior、ActionController と新データ読み込みを実装。Scene の生成・解放、入力と更新の順序を一本化 | 1 状態と複数状態が同じ経路を通る。割り込みの入れ子、復帰、死亡による破棄、停止と Step の単体テストが通る |
| 12.5.2 Toby | v9 の Player を Courier の 1 状態へ移す。入力から移動・向き・待機を要求。ゲーム固有の磁石は C++ Action として登録し、星とラウンドの進行は RunScene に残す | 入力を一度だけ消費し、移動、足音、磁石の再使用、ポーズ復帰が再現できる |
| 12.5.3 Master | v10 の Waiting / Greeting を移す。InDeliveryRange を Agent の条件、Welcome.lua の注視を共通 Action へ接続。受け渡しの成立とクリアはシーンが判定 | 距離 3.5 の出入りで遷移し、1.5 秒の注視を再現。星が揃う前にクリアできず、受け渡しで終了したフレームに磁石が発動しない |
| 12.5.4 最初の到達点 | 新データのみを配置し、ビルド先から `./GameApp --game StarRelay` で起動 | GL / Vulkan で Run の開始、回収、被弾、受け渡し成功、時間切れ、再挑戦を確認。旧データや OniTaiji の素材がない環境で再現する |
| 12.5.5 クリーンビルドと回帰確認 | StarRelay 専用構成に CTest を登録。v11 の参照と必須 Action を検査 | Release で状態機械・JSON 往復 1 件、GL / Vulkan の成功・時間切れ各 2 件の計 5 件に合格 |

### 実装上の境界

- [RunScene](../../Game/StarRelay/Scenes/RunScene.cpp) は行動定義が外部にある v12 のみを選択する。他のプロジェクト向けの旧読込処理は Phase 14 まで残る。単独構成は通常の全ゲーム構成とは別に検証する。
- [専用テスト](../../tests/Smoke/StarRelaySmoke.cpp) は仮想ゲームパッドで移動・磁石・決定を入力する。星・トゲへの接触は位置を設定し、再挑戦は GameFlow の RequestRestart を呼ぶ。メニューの手動操作や通しプレイは検査範囲外。
- Phase 12.5 の Action は同期的な要求の受付と実行まで。複数フレームの攻撃の競合管理・中断、敵味方の移行は Phase 14 で扱う。Lua は師匠の出迎え通知で使用する。共有定義の編集・検証 UI は Phase 13 で扱う。

## Phase 13　Studio の編集機能を分ける

Character Designer 内で Behavior Designer に切り替える。ゲーム選択、アセット参照、未保存管理、モデル表示、プレビュー実行基盤を共有する。従来の v9/v10 は移行まで旧画面を使う。

| 順番 | 画面・機能 | 完了条件 |
|---|---|---|
| 13.0 共通プロジェクト | [Project.cpp](../../tools/Studio/CharacterDesigner/Project.cpp) の読み書きと検証を UI から分離。ゲーム単位で ID と参照元を索引化 | ファイル欠落、重複 ID、必要な能力の不足をキャラクター・状態・対象 ID 付きで表示。本編と同じ判定を使う |
| 13.1 Character Designer | 外見、身体、モーション、Status、Sensor、Action の設定と行動定義の選択に集中。単体動作の試行、行動編集へ移動するボタンを用意 | Master を複製して同じ行動を割り当てても、元の個体や共有定義を書き換えない |
| 13.2 Behavior Designer | StatePanel、LuaEditor、API Reference を移す。状態一覧、Agent の遷移表、選択中の C++ 引数または Lua ソースを表示 | Master から開き、共有先を確認して編集または複製できる。テスト用キャラクターの選択は定義に保存しない |
| 13.3 統合プレビュー | BehaviorTest と PlayerTest の共通実行部分を抽出。入力・標的・イベントを再現し、遷移理由、復帰先、Action の採否を表示 | 往復時に未保存編集を保持。Master の注視時間を変更し、保存・再起動・本編で確認。壊れた Lua の復旧、Pause、Step、ゲーム切替を画面と自動テストで検証 |

[プロジェクトテスト](../../tests/Smoke/BehaviorProjectTests.cpp)は一時コピーで複製、参照、引数と遷移の保存、欠落、別プロジェクトでの索引初期化を検査する。[プレビューの統合テスト](../../tests/Smoke/DesignerRuntime.cpp)は GL と Vulkan で ImGui の Test draft と Back to Character を実行し、停止、Step、割り込み復帰、Lua 読み込み失敗からの復旧と再生成後の注視時間を検証する。別ゲームへの切替は登録と索引の分離を自動確認した。実際のウィンドウでの全操作の手動確認は残る。

## Phase 13.5　Action 登録の一本化と Lua Behavior（実装済み）

[詳細設計・コード例・完了条件](behavior-13-5.md)。StarRelay で、Action を一度登録すると両言語から呼べること、同じ State で実装言語を切り替えても要求と結果が一致することを確認する。ゲームをリンクしない編集環境には API 一覧と Lua 補完用ファイルを渡す。

今後の検討項目として、Ingame エディタから実行中のシーンに Action を要求し、磁石などシーン固有の効果と消費を確認できる方法を検討する。単体プレビューには代替のゲーム処理を置かない。

## Phase 13.6・13.7（実装済み）

[制作体験と継続 Action の詳細設計](behavior-13-6-7.md)。グラフ、Lua 補完、単体デバッグ、巡回の制作検証を先に行い、次に継続・完了・中断・競合管理を扱う。

## Phase 14　OniTaiji の移行

| 順番 | 作業 | 完了条件 |
|---|---|---|
| 14.0 Player | Toby の Field / Battle、入力、剣、魔法、常駐戦闘を移す。上記の一撃の規約を適用 | HP・MP と HUD、詠唱、発射済みの弾を維持。入力と状態切替で消費が重複しない |
| 14.1 NPC | Noriko などの待機、巡回、注視、会話を移す | 会話終了後に巡回先を維持し、割り込み中の死亡で復帰しない |
| 14.2 Enemy | Cactoro、Bunny、Dino、Orc を移す | 標的消失、帰還、被弾、死亡、再出現を確認 |
| 14.2 Companion | Ninja の標的とリーダーを分離する | 合流、待機、戦闘からの復帰を確認 |
| 14.3 全体復旧 | 他のゲーム、ツール、C++ 出力、テンプレート、手引き、テストを監査。旧経路と移行専用の暫定処理を撤去 | 通常構成の CMake・Xcode と全テストが通り、GL / Vulkan で両ゲームが動く。Studio でゲーム間の登録や設定が混ざらない |

### Phase 14.0 実装結果

[Toby の操作と戦闘](../examples/onitaiji-player.md) を参照。Field と Battle は C++。Dialogue は Push / Pop、Dead は Reset で割り込む。標的の変更による遷移は継続技の終了後に評価する。Player の移行に伴い旧入力 Lua とその操作名登録を削除した。NPC、Enemy、Companion は次の段階で移行する。

### Phase 14.0.5　Player の実装を整理する（設計）

目的は、入力の変更、技の追加、状態の変更をそれぞれ一か所で追えるようにすること。対象は Toby と共通実行基盤。NPC・Enemy の移行は 14.1 以降に残す。目安はゲーム側の Player 定義・登録・常駐処理を合わせて 150〜250 行。個別の弾とエフェクト、HUD は別に数える。

1. **ToyKit の共通部品**　既存の ResourcePool と Cooldown に消費と再生成功をまとめる薄い仕組みを足す。AttackAction は開始、発動通知の一度だけの受理、次の更新での発動、終了と中断を担当する。判定時計は CharacterCombat に一本化する。HP は Character が持ち、既存の API を使う。Behavior と個体ごとの Action 登録を型で指定できるようにする。
2. **ゲームの実装**　Field と Battle は共通の C++ 入力を使う。剣、火球、回復は独立した Action とし、攻撃設定と発動効果を近くに置く。MP、共有クールダウン、発射済みの弾、回復演出だけを個体の寿命で管理する。弾の追尾などゲーム固有の仕様は Kit に持ち込まない。使用例が一つの汎用マネージャーは当面作らない。
3. **旧経路の撤去**　Player 専用 Lua の入力以外の残り（技設定、MP、演出）も C++ に回収し、二重定義と通知専用 API を撤去する。登録済み Action を C++ と Lua の両方から要求する経路を維持する。Toby の ID と StateGraph は維持する。
4. **検証**　剣は魔法の待ち時間と独立。火球は MP 10・2 秒、回復は MP 25・4 秒・HP 30、自然回復は毎秒 4。開始失敗時の消費なし、重複通知、被弾・会話・死亡の中断、発射後の状態切替、HUD、複数個体の分離を確認する。生成 API、CTest、GL / Vulkan、保存と再読込、Xcode Debug を確認する。

### Phase 14.0.5 実装結果

- [Toby](../examples/onitaiji-player.md) の入力・技・演出・MP を C++ に統一した。Player 専用の Lua と通知 API は撤去。Player の Lua 実装は改めて検討する。StarRelay と既存の NPC の Lua は継続。
- 共通の AttackAction / MagicAction と個体別登録 ResidentActions を追加した。Field と Battle は同じ PlayerBehavior を使う。PlayerCombat を廃止し、各技と、状態を越えて残る PlayerState に分けた。
- ゲーム側の Player 実装は C++ 626 行から 215 行。比較範囲は入力、技、登録、常駐処理。共通部品、弾や演出の実体、シーン、HUD、削除した Lua は含まない。

### Phase 14.1 / 14.2 実装結果

[NPC と Enemy の対応表](../examples/onitaiji-npc.md)の6定義を StateGraph と Lua に移行。攻撃判定や死亡後の処理は C++ が担当する。

[Ninja](../examples/onitaiji-character-loading.md#味方の-ninja) も移行した。FollowLeader.lua で追従と待機を選び、戦闘は当初、敵と共通の MeleeBattle.lua で処理していた。14.5.5 で Ninja_Battle.lua に独立させた。リーダーと戦闘対象の参照は独立し、合流中の索敵停止は ToyKit が担う。

## Phase 14.5　Behavior Designer 再設計（14.5.6 まで実装済み）

[画面案・標準 Lua プリセット候補・実装フェーズ](behavior-designer-redesign.md) を参照。左で State を選び、右でプリセット・C++ 定義・Lua を編集する。グラフはキャラクターごとに独立させ、ゲーム側の Lua は1 Behavior 1ファイルで完結させる。共通処理は Action と API に集約する。Lua プリセット5種に加え、C++ の Idle、Patrol、Inactive を選択できる。新規キャラクターは C++ の Idle から始める。

[14.5.6 の統合検証と直接依存一覧](behavior-designer-redesign.md#1456-統合検証) を Phase 15 の入力にする。現在は登録時に未割り当ての Lua 定義も読み込むため、割り当て済みの一覧だけで配布ファイルを削減しない。

## Phase 14.6

[Behavior Designer の独立ウィンドウ（案 A）](behavior-window.md)

## Phase 14.7

[Behavior Designer の編集画面を簡素化](behavior-simple.md)

## Phase 14.8

[Lua から使用する Action を抽出する](behavior-action-inference.md)

## Phase 14.9

[Behavior から Action を自動装備する](behavior-auto-equip.md)

## Phase 14.10　旧仕様と未使用コードの整理

[撤去範囲](behavior-cleanup.md)に沿い、Character JSON は v12、シーンでの行動は CharacterRuntime に統一した。
[OniTaiji のプロローグ](../../Game/OniTaiji/src/PrologueScene.cpp) の演者はシナリオだけが操作する。

| 段階 | 作業 | 完了条件 |
|---|---|---|
| 14.10.0 | 旧機能とファイルの参照元をゲーム・Designer・テスト・ビルド定義・登録 ID から分類 | 未使用、テスト専用、旧形式専用、現役の用途を区別し、削除前の比較項目を確定 |
| 14.10.1 | 未使用の内部コードを削除し、テスト専用の補助関数を整理 | CreateLuaBehavior など実製品と異なる作成経路を点検し、必要なテストは現行経路で維持 |
| 14.10.2 | 旧 Designer の編集・再生操作を RuntimePreview と比較し、必要な操作を移す | BehaviorTest、PlayerTest に依存するテストを置換し、保存・再起動・テスト相手指定を確認 |
| 14.10.3 | 旧シーン生成経路と演者の生成を分離 | プロローグの待機・演出・対象参照、フィールドの戦闘と追従を確認してから不要な経路を撤去 |
| 14.10.4 | v9 / v10 の読み書きと旧 API の残存参照を再確認し、撤去範囲を確定 | 非対応ファイルの明示的な診断、CMake・Xcode の参照、操作ガイド、両ゲームの実行と配布一覧を確認 |

旧経路を使うテストを削除するだけでは完了としない。未割り当ての Lua、文字列で登録した実装、共用のパラメーターは参照件数だけで削除しない。

## Phase 15 以降の進捗と提案

既定の 15（配布）と 16（性能）を維持する。Phase 15.0 の[依存診断](behavior-designer-redesign.md#phase-150-lua-依存診断)と Phase 15.1 の[配布対象一覧](behavior-designer-redesign.md#phase-151-配布対象一覧)、Phase 15.2 の[単体配布](behavior-designer-redesign.md#phase-152-単体配布)を実装済み。Phase 16.0 の[計測方法と基準値](character-benchmark.md)を記録した。Phase 16.1 では[生成処理の最適化](character-benchmark.md#phase-161生成処理の最適化)、[描画と Actor 更新の最適化](character-benchmark.md#phase-161描画と-actor-更新の最適化)、[戦闘時の接地判定の最適化](character-benchmark.md#phase-161戦闘時の接地判定の最適化)、[床候補の空間分割](character-benchmark.md#phase-161床候補の空間分割)を実施した。

| フェーズ | 作業 | 完了条件 |
|---|---|---|
| 15.0 依存診断（実装済み） | 14.8 の解析を再利用し、Lua 原本・宣言・Action カタログを読み取り専用で照合。動的指定は要確認として分ける | 外部編集による追加・削除、未登録、役割違反をファイルと State 付きで報告。既存の両ゲームと異常系を CI で検証 |
| 15.1 配布対象の確定（実装済み） | 選択ゲーム、Kit プリセット、未割り当て宣言、関連 Lua と必要モジュールを列挙。解決できない依存を明示 | 未割り当てでも起動に必要なものを落とさず、欠落・古いコピー・混入を検出 |
| 15.2 単体配布（実装済み） | 空の出力先にゲームごとに出力し、開発ツリーを参照できない場所から起動 | StarRelay の受付・巡回、OniTaiji の戦闘・追従が動き、再出力で古いファイルが残らない |
| 16.0 性能の基準（実測済み） | 同一機材・配置・ビルド条件で個体数を増やし、生成・更新・描画・Lua メモリを分けて測る | 平常時、多数戦闘、再出現の中央値・上位遅延・メモリ推移を再現できる |
| 16.1 改善（生成・描画・Actor 更新を実施） | 計測で負荷の大きかった箇所に限定して改善 | 同じ条件で前後比較し、挙動と保存形式の回帰がない |
| 17 ゲーム内確認 | 実ゲームで対象を選び、現在 State、遷移理由、Action 結果と拒否理由を読み取り専用で表示 | Designer では再現できないサービス依存の動作を実機で追える。書き換え・再読込は別途判断 |

**追記**　当時保留していた Toby の Lua 版は 16.4 後に実装した。両実装の比較は冒頭の Phase 17.3 案を参照。

## Phase 16.2　性能計測と状態確認の分離

F4 の別ウィンドウはゲームと同じループで UI を構築し、独自に Present する。この時間はフレーム間隔に含まれるがゲームの Draw の外にある。F4 を開かずに CPU・GPU の詳細まで確認できるようにする。

| 段階 | 作業 | 完了条件 |
|---|---|---|
| 16.2.1 | F3 を非表示 → Compact → Profiler → 非表示の順に切り替える。F4 は状態確認と描画設定に絞る | F3 はゲーム内だけで描画。FPS 履歴と任意の GPU 計測は F3 が管理し、F4 の開閉から独立する |
| 16.2.2 | フレーム間隔と CPU の更新内訳・描画・待ち・開発 UI 時間を区別する | 同じ完了フレームの値を表示。別ウィンドウの処理が含まれる範囲を明記し、GPU 時間を CPU に加算しない |
| 16.2.3 | 操作説明と回帰テストを更新する | GL と VK で F3 の切替、F4 との併用、GPU 計測停止、別ウィンドウなしの操作を確認する |

Compact は FPS グラフ、Frame、Update、Render、描画回数を短く表示する。Profiler は詳細な更新時間、描画統計、GPU 計測の開始・停止とパス一覧を提供する。GPU 計測は初期 OFF とし、未対応や結果待ちも区別する。F4 の設定変更、各種インスペクター、別ウィンドウが使えない場合のゲーム内表示を維持する。

オーバーレイにも負荷があるため、UI 時間を引いて仮想の FPS を表示しない。無表示での記録・CSV 出力、F4 の更新頻度制御は別途検討する。

### Phase 16.2 の検証結果

16.2.1〜16.2.3 を実装した。[操作と計測区間](../reference/toylib/12-engine-developer.md)を参照。OverlaySmoke で GL・VK と editorWindow のオン・オフを組み合わせ、F3 の押下・長押し、F4 との併用、GPU 計測停止、別ウィンドウ時間の内訳を確認した。

Apple M4 Pro、Debug、1280 × 720 の OverlaySmoke の Room に一時的な計測を追加し、通常のテスト開始前に下表の順で各 220 フレーム実行した。target_fps は 0、GL は VSync をオフ、VK はテスト初期設定のまま。GPU 計測はオフ。各状態の先頭 40 フレームを除いたログの中央値を ms で示す。各 180 件、VK の F4 のみ抽出できた 179 件を使用した。計測用のログ出力は検証後に取り除いた。

| 表示 | GL Frame | GL Developer UI | VK Frame | VK Developer UI |
|---|---:|---:|---:|---:|
| 非表示 | 0.229 | < 0.001 | 16.676 | < 0.001 |
| F3 Compact | 0.262 | 0.038 | 16.655 | 0.194 |
| F3 Profiler | 0.310 | 0.070 | 16.668 | 0.296 |
| F4 別ウィンドウのみ | 16.328 | 12.296 | 16.465 | 0.691 |

GL で F4 を開いた場合、別ウィンドウの構築・描画・提示を合わせた CPU 時間の中央値は 12.296 ms だった。個々の SDL 呼び出しの内訳は未計測。実ゲームの FPS を予測する値ではない。F3 は別ウィンドウを必要としないが、オーバーレイ描画の負荷は残る。

## Phase 16.5　ゲームのコンストラクタから CharacterModule を登録する

目的はゲーム本編、リンク済み Designer、CharacterAPI が同じ定義を使うこと。ゲームの Application コンストラクタに Register<Toby>() を一度書く。Toby は toy::kit::CharacterModule を継承し、必要な関数だけを override する。登録対象はゲーム単位で、キャラクターを生成するたびに Application を起動しない。

| 段階 | 内容 | 確認方法 |
|---|---|---|
| 16.5.1 | ToyKit にモジュール登録とプロジェクトごとの定義取得を追加。派生オブジェクトの構築後に RegisterActions、RegisterBehaviors、RegisterConditions を呼ぶ | 複数モジュールが共存し、再起動で二重登録されず、同一 ID の衝突を検出できる |
| 16.5.2 | OniTaiji と StarRelay の登録を移行。シーンは実行時のサービスだけを供給し、Toby の MP は生成後の個体から参照する | 二人のプレイヤーで MP が独立し、再生成で古い HUD 参照が失効する。StarRelay の磁石も実行できる |
| 16.5.3 | Designer と API 生成の入口を揃え、公開手順とテストを更新する | ゲーム起動前にも両ゲームの API を取得でき、生成ファイルが一致する。未リンク時は既存のカタログ表示と実行制限を保つ |

**起動経路**　リンク済みゲームを識別するためのファクトリーと、キャラクター定義を分離する。ツールがゲームより先に定義を必要とした場合は、コンストラクタの登録だけを利用し、ウィンドウ初期化・ConfigureGame・シーン生成は行わない。ゲームの実体やシーンへの参照を登録情報に残さない。生成物は Studio/Generated の CharacterAPI.json と BehaviorAPI.lua を維持する。

**寿命**　登録時には Action の生成方法と Behavior の必要 Action、遷移条件を定義する。個体生成時に必要な実行状態とサービスを結び付ける。TobyState の MP、待ち時間、火球などは個体ごとに持つ。HUD は読み取り専用とする。既存 ID、StateGraph、Lua の呼び出し方は変更しない。

### 16.5.1〜16.5.3 の実装結果

ゲーム側の登録箇所は [Application のコンストラクタ](../../Game/OniTaiji/src/GameApp.cpp) に集約した。シーン登録は従来どおり ConfigureGame が担当する。

```cpp
Application::Application() : GameApplication("OniTaiji", "Oni Taiji")
{
    Register<onitaiji::Toby>();
}
```

1. [CharacterModule](../../ToyKit/include/KitCharacter/CharacterModule.h) を継承し、必要な関数だけをオーバーライドする。RegisterActions で Action を登録し、RegisterBehaviors で C++ の型と必要 Action を対応付け、RegisterConditions で遷移条件を登録する。ID は既存の JSON・Lua と同じ完全名を指定する。
2. コンストラクタで Register を呼ぶ。複数のモジュールを追加でき、ゲーム再起動時に同じ型は重ねない。登録用オブジェクトは登録終了時に破棄される。コールバックにモジュールの this を保存しない。
3. 個体ごとの値は [Toby の実装](../../Game/OniTaiji/src/Toby.cpp) のように状態型の Create で生成する。シーンは生成後に Toby::Magic から HUD 用の弱参照を受け取る。[StarRelay](../../Game/StarRelay/Scenes/Delivery.cpp) のようにシーンの機能が必要な場合は ConfigureRuntime でサービスを渡す。

### Designer が登録を取得する経路

- **リンク済み Studio**　GameFactories.h の生成時に Game の Entry.h から Application の型を取得する。ゲーム名ごとの表に保持するのは起動用の関数とモジュールの登録関数。Designer は [ForProject](../../ToyKit/src/KitCharacter/CharacterRegistry.cpp) で個別の Registry を組み立てる。最初の参照時に未登録なら Application を一時構築するため、ゲーム固有のウィンドウ操作やシーン初期化はコンストラクタに書かない。
- **API 生成ツール**　ランチャーを使わず、[同じ Entry.h から生成した入口](../../cmake/CharacterProject.cpp.in) をリンクする。Catalog から CharacterAPI.json と BehaviorAPI.lua を生成する。CMake の通常ビルドは出力先のコピーを更新する。ソース側を更新するときはリポジトリ直下から `build/CharacterAPI OniTaiji Game/OniTaiji/Studio/Generated --write` を実行する。ビルドディレクトリ名は環境に合わせる。
- **未リンクの Designer**　生成済み一覧から候補と依存情報を復元する。ゲーム固有の C++ 実装が必要なプレビューでは未リンクの依存先を表示する。実際のサービスの挙動確認は Phase 17 で扱う。

16.5.3 まで個別指定していた新規ゲームのリンク対象と出力先も、16.5.4 で自動化した。

## Phase 16.5.4　ActiveGames から API 生成対象を決める

新しいゲームの登録は Game/ActiveGames.txt と Application の Register<T>() に集約する。API 用にゲーム名や個々のソースを追記する手順をなくす。以下はホストで動く CMake の Studio ビルドが対象。Xcode のランチャーは引き続き同じ Entry.h 一覧から登録入口を作る。

| 段階 | 設計 | 確認 |
|---|---|---|
| A　登録の有無を判定 | ゲームのコンストラクタを通して登録されたモジュールを調べる。未登録なら自動生成と照合をスキップする。登録中の例外は失敗として扱う | オプションの自動処理と、誤ったゲーム名をエラーにする従来の明示的な --write / --check を区別する |
| B　ビルドを統合 | ActiveGames.txt を再解析せず、選択済みの launcher_entries から Game 直下の Entry.h を抽出する。ツールと Sandbox は除外し、ToyGen 専用作品は既存の分類を利用する。同じ候補一覧からリンク対象、生成処理、ゲーム別の CTest を作る | 一覧の増減で CMake が再構成され、空でもビルドできる。StarRelay 限定ビルドは既存の選択を優先する |
| C　回帰確認 | 通常構成、ゲームの追加・除外、モジュールなし、ソースの不一致を確認し手順を更新する | 非選択作品を CharacterAPI にリンクしない。単体配布とゲーム固有テストの対象は独立させる |

通常ビルドは実行先の Game/<ゲーム名>/Studio/Generated に CharacterAPI.json と BehaviorAPI.lua を出力する。ソース側のファイルは自動で書き換えず、既存の --check 相当の検査で差分を検出する。選択から外したゲームのファイルは削除しない。クロスコンパイル時はターゲット用の生成ツールをホストで実行しない。

### 16.5.4 の実装結果と追加手順

1. Game 直下にゲームのフォルダを作り、[ActiveGames.txt](../../Game/ActiveGames.txt) にフォルダ名を一行追加する。フォルダ名は C++ の識別子にできる名前を使う。
2. ゲーム直下の Entry.h から `game_entry::<ゲーム名>::Application` とランチャーの表示名を参照できるようにする。GameApplication に渡すプロジェクト名もフォルダ名に揃える。モジュールのファイル名は自由で、サブフォルダ内の .cpp も収集する。
3. Application のコンストラクタで `Register<Hero>()` などを呼び、通常ビルドまたは `cmake --build build --target GenerateCharacterAPI` を実行する。Studio を起動せずに出力できる。PrepareRun でもリソースコピー後に生成する。
4. ソース側の一覧を新規作成・更新するときだけ、リポジトリ直下から `build/CharacterAPI MyGame Game/MyGame/Studio/Generated --write` を実行する。MyGame は実際のゲーム名に置き換える。自動生成された `MyGameAPIIndex` テストはソース側と登録内容の不一致を検出する。

[選択処理](../../cmake/CharacterAPI.cmake)はビルド時のリンク範囲を決め、Register は実行時に公開する機能を決める。Studio と CharacterAPI は別の実行ファイルであり、Registry を直接共有しない。API 出力が不要な作品ではファイルを作らず、対応する検査がある場合は Skipped とする。単体配布の対象追加は別途行う。

一時プロジェクトで任意の名前の .cpp を使う新規ゲーム、モジュールなし、Raw、ToyGen を混在させた。対象の除外・再追加、対象ゼロ、StarRelay 限定構成、生成済み一覧の差分検出を確認した。

## Phase 16.6　ToyKit の実行基盤と Studio の制作機能を分ける

実行データの形式と解釈は ToyKit が定義する。Studio はゲームの C++ 登録を参照して JSON と Lua を作成・検証し、同じ ToyKit でプレビューする。手書きのデータにも同じ検証と実行規約を適用する。既存の Studio/ は実行データの保存先として維持する。ディレクトリ名とエディタのリンク有無は独立している。

| 段階 | 現状と変更 | 完了条件 |
|---|---|---|
| 16.6.0 調査 | CharacterRuntime.h に登録・個体・共通型が混在し、StateGraph.cpp がカタログ照合と出力も担当。ゲームと Designer が ForProject を共用し、配布一覧にもカタログが入る | 以降の責務と検証範囲を定義する |
| 16.6.1 登録 | 共通型、CharacterRegistry、個体の CharacterRuntime を分ける。グラフの読み書きは StateGraph.cpp に残す | CharacterModule と登録処理を個体実装から独立して利用できる |
| 16.6.2 出力 | ToyKit に CharacterAPIExporter を置く。専用 CLI は引数と終了コードを担当する | 出力と読み取り専用の照合を Studio なしで利用でき、両ゲームの生成内容が一致する |
| 16.6.3 ビルド | TOY_BUILD_STUDIO=OFF で制作ツールを除外する。API ツールのビルドを StudioDocuments から独立させる | 通常版の編集機能を維持し、無効時は単体ゲームと API ツールを Studio なしでビルドできる |
| 16.6.4 実行 | ゲームの生成経路を ForRuntime に統一し、生成済みカタログの照合・未リンク時の復元は ForProject に限定。配布対象から Generated を外す | プレイヤー、NPC、敵、仲間が C++ 登録と実行データだけで動く。未登録の機能は実行時検証で検出する |
| 16.6.5 検証 | 壊れたカタログ、カタログなし、未リンク編集、配布と再起動を検証し、ビルド手順を更新する | 通常の CTest、Studio 無効ビルド、両ゲームの単体起動を確認する |

開発時の依存監査はソース側の Generated を引き続き使用する。配布先での参照は不要にする。Registry の登録元は CharacterModule のまま。既存の Action ID、JSON 形式、Lua API、ActiveGames の選択方法は変更しない。

### Phase 16.6 の利用手順と検証結果

ゲームは CharacterModule で C++ の実装を ToyKit に登録する。本編の ForRuntime はその登録と標準機能、ゲームの JSON・Lua から個体の動作を組み立てる。Designer の ForProject は同じ登録処理に加えてカタログを照合し、ゲームをリンクしていない場合も編集用の定義を復元する。復元した定義だけではゲーム固有の C++ 処理を実行できない。

Studio を省いたネイティブビルドでは次のように対象を選べる。通常の CMake ビルドでは TOY_BUILD_STUDIO は ON。Xcode プロジェクトは引き続き Studio を含む。

```sh
cmake -S . -B build/game -DTOY_BUILD_STUDIO=OFF -DBUILD_TESTING=OFF
cmake --build build/game --target StarRelayStandalone OniTaijiStandalone
cmake --build build/game --target GenerateCharacterAPI
cmake --build build/game --target PackageStarRelay PackageOniTaiji
```

- Standalone は本編の実行ファイルを作る。API 生成は不要。
- GenerateCharacterAPI は任意。ActiveGames.txt で選択したゲームの登録から ToyKit の CharacterAPIExporter がビルド先の一覧を作る。ソース側を更新するときだけ、例えば単一構成のビルドならリポジトリ直下で `build/game/CharacterAPI OniTaiji Game/OniTaiji/Studio/Generated --write` を実行する。照合だけなら `--check` を使う。
- Package は Python でソース側のカタログを使って依存関係を確認し、実行ファイルと必要なアセットをまとめる。Game 配下の Studio フォルダには実行用の Characters、StateGraphs、Scripts/Behaviors もあるため、フォルダごと削除しない。Generated は配布しない。

macOS の Debug で通常構成の CTest 42 件と Studio 無効構成の 36 件が成功。Xcode の Studio もビルドした。Studio 無効構成で作った両ゲームの配布物を一時フォルダに移し、Generated が存在しない状態で単体起動と終了、StarRelaySmoke と GameplaySmoke を確認した。

## Phase 16.7　Action・Behavior を継承と override、型の一行登録に揃える

ゲーム作者は定義と実行処理を同じクラスに置き、CharacterModule では `Action<SlashAction>();` と `Behavior<TobyField>();` のように列挙する。ゲームの Register<T>() と Condition は維持する。暗黙のグローバル登録は行わない。

| 段階 | 実装と検証 |
|---|---|
| 16.7.1 | ToyKit に即時・継続・シーンサービスの Action と Behavior の定義用基底を用意する。Id、Description、RequiredActions、Defaults と実行フックを override する。StarRelay でサービスと既定値を検証する |
| 16.7.2 | プレイヤー用モジュールで個体データを共有し、攻撃と魔法の排他・被弾中断・消費処理を Kit に集約する。Toby の対象操作、三つの技、Field と Battle を移行する |
| 16.7.3 | 単体テスト、両ゲームのカタログ照合、Studio 有無のビルドとゲームの動作で確認し、登録手順を更新する |

登録時は引数なしの一時インスタンスから定義だけを読む。コンストラクタと定義取得は副作用を持たず、個体やシーンを参照しない。実行時は個体ごとに共有データを一度生成し、技ごとに新しい実行インスタンスを作る。ActionSpec、ActionPolicy、ResidentActions は Kit 内部で扱う。Behavior の必要 Action は C++ 側で明示し、同一 ID の Lua 版も引き続き利用する。ID、実行順、JSON、Designer と API 出力形式は変更しない。

### Phase 16.7の登録手順

1. [CharacterModule.h](../../ToyKit/include/KitCharacter/CharacterModule.h) の基底クラスを選ぶ。Action は `Id()` と `Description()`、Behavior は `Id()` と `RequiredActions()` を override する。
2. 下表の実行処理や設定を同じクラスに書く。必要な Action の ID を Behavior に列挙する。登録だけでは各 Behavior に使用権限は付かない。
3. モジュールの `RegisterActions()` に `Action<ReleaseAction>();`、`RegisterBehaviors()` に `Behavior<TobyField>();` のように一行ずつ追加する。新規モジュールならゲームのコンストラクタに `Register<onitaiji::Toby>();` のように一度だけ登録する。
4. ビルド後に Designer でステートに割り当てる。未リンク環境に渡す場合は Phase 16.6 の手順で API 一覧を更新する。

| 基底クラス（toy::kit） | 実装する内容 |
|---|---|
| InstantAction | Execute で処理して成功可否を返す。入力を必須にする場合は RequiresInput も指定 |
| Action | Start で開始し、Update(float) から Finish() を呼んで終了。実行中のキャラクターは Body() で取得 |
| ServiceAction | Service でシーンが提供するサービス名を返す。[StarRelay の磁石](../../Game/StarRelay/Scenes/Delivery.cpp)を参照 |
| PlayerAttack&lt;状態型&gt;、MagicAction&lt;状態型&gt; | Motion と技固有の効果を指定。[Toby の追加手順](../examples/onitaiji-player.md)を参照 |
| Behavior | Input、Tick、Lifecycle の必要な処理を実装。既定値が必要なら Defaults を指定 |

同じ状態型の技は一つの個体内で状態を共有する。状態型の Create が対象外の個体に空のポインタを返すと、その技は実行できない。ゲーム固有の C++ 実装が未リンクの場合、Designer は従来どおり一覧と依存関係だけを復元する。

macOS で通常構成 42 件、Studio 無効構成 36 件の CTest と Xcode Debug ビルドが成功。GameplaySmoke と StarRelaySmoke は OpenGL、Vulkan の両方で確認した。

## Phase 16.8　C++ で StateGraph を定義し Designer に展開する

> 以下は当時の方式。Phase 16.10 で C++ 原本の全体保存と同名 JSON 優先を廃止した。現行の操作は [Designer の手順](designers/character.md) を参照。

CharacterModule の RegisterStates でグラフ ID と初期状態を指定し、State、Behavior、Lua、On、AnyState で状態と遷移を記述する。登録順を遷移の評価順とし、Change、Push、Pop、Reset、Agent 設定、状態パラメーターを扱う。実行形式は既存の StateGraph に統一する。

- 選択順はプレビューの下書き、同名の JSON、登録済み C++ 定義。Character の stateGraph で ID を指定する。JSON が存在して壊れている場合はエラーとし、C++ で隠さない。C++ 定義も既存の構造検証と個体別の依存検証を通す。
- Designer は JSON がない定義も一覧に表示し、初回保存で JSON を作成する。既存 JSON がある場合も明示操作で C++ 原本を下書きに読み込める。未保存変更を保護し、ディスクは保存時だけ変更する。以降のゲーム実行は保存した JSON を優先する。
- 未リンクの Designer と配布前監査のため CharacterAPI.json に定義データを追加する。本編は登録済みの型を使い、Generated の配布や参照は不要。既存の JSON と Lua は残す。

| 段階 | 作業と検証 |
|---|---|
| 16.8.1 | ToyKit の記述 API、登録、実行時の選択と診断。重複や不正な遷移を検出 |
| 16.8.2 | Toby の実例とカタログ入出力、JSON がない場合の配布前監査。既存 JSON との一致を確認 |
| 16.8.3 | Designer の一覧、原本の読み込み、初回保存、再読込、既存ファイルの保護 |
| 16.8.4 | C++ 単独実行と JSON 優先、未リンク編集、両ゲームのビルド・動作を検証し、利用手順を記録 |

### C++ でグラフを追加する手順

[CharacterModule](../../ToyKit/include/KitCharacter/CharacterModule.h) で `void RegisterStates() override;` を宣言する。次の例は [Toby](../../Game/OniTaiji/src/Toby.cpp) の探索と戦闘を、プリセットを使わずに書いたもの。Character の stateGraph を Toby にするとこの ID が選択される。

```cpp
void Toby::RegisterStates()
{
    auto graph = Graph("Toby", "Field");
    graph.State("Field").Behavior<TobyField>()
        .On("OniTaiji.Toby.TargetLocked", "Battle");
    graph.State("Battle").Behavior<TobyBattle>()
        .On("OniTaiji.Toby.TargetReleased", "Field");
}
```

- Graph の引数はグラフ ID と初期状態。Behavior の型は RegisterBehaviors にも登録する。Kit 標準の動作は `Behavior("ToyKit.Inactive")` のように ID で指定できる。Lua 版は宣言とスクリプトを用意する。Battle を Lua で動かす場合は `Lua("OniTaiji.Toby.Battle")` に変更する。
- `graph.Agent()` から検知距離や対象選択を設定する。状態の `Parameters({{"speed", 2.f}})` は Behavior の後、On の前に指定する。必要なら第 2 引数にスキーマ ID を渡す。
- On の条件には登録済みの完全な ID を使う。第 3 引数の既定は Change。全状態からの割り込みは AnyState、状態の宣言順と遷移の優先順を分ける場合は From を使う。Pop の遷移先は空文字にする。
- [Designer の操作](designers/character.md)で保存した JSON を本編に反映するにはシーンを再生成する。シーン内では定義をキャッシュする。C++ 原本を変更したらビルドし、未リンク編集や配布前監査には更新した CharacterAPI.json を渡す。

### 16.8.5　Toby の標準構成を C++ に統一

同名の StateGraph JSON を外し、Field と Battle は型で登録する。Dialogue と Dead を含め、全状態と遷移は Toby::RegisterStates が提供する。キャラクターの外観やモーションの JSON は維持する。Lua 版は Designer の選択肢として残す。配布物の一時コピーから Generated、Toby のグラフ JSON、Toby の Lua 版と宣言を除いて単体起動を確認した。通常構成の CTest 42 件、Studio 無効構成の 36 件と OpenGL・Vulkan の保存・再起動テストが成功した。

## Phase 16.9　ステートマシンのプリセットと Designer への展開

実行は既存の CharacterStateMachine と Agent に任せる。ToyKit のプリセットは StateGraph を組み立てるクラスとする。基本構成を作ってから Configure() を一度呼び、派生クラスでは State("Field").Behavior<TobyField>() のように同じ ID の行だけを差し替える。新しい ID は追加し、遷移やパラメーターも編集できる。通常の Graph() の重複検出は維持する。CharacterModule から StateMachine<T>("ID") の一行で登録する。

| プリセット | 初期構成と対象 |
|---|---|
| Empty | 編集を開始できるよう Main に Inactive を割り当てる |
| Idle | 待機、会話への割り込みと復帰、死亡 |
| Patrol | 巡回、警戒、戦闘、帰還、死亡。戦闘用センサーがない NPC は巡回と会話、死亡を使う |
| Player | Field、Battle、Dialogue、Dead。攻撃中のロック切替で技を中断しない |
| Enemy | Idle、Chase、Battle、Return、Dead。追跡から近接攻撃に移る |
| Companion | Follow、Battle、Return、Dead。離脱時はリーダーに合流する |

Designer とゲームは同じ生成処理を使う。Role に適合する候補と状態を提示し、選択した構成を独立した下書きに展開する。元のグラフや C++ 原本は書き換えず、既存編集の保護、保存時検証、共有時の複製は通常のグラフと共通にする。JSON に継承関係を保存しない。

| 段階 | 作業と確認 |
|---|---|
| 16.9.1 | 継承・一行登録、Player、Idle、Empty と Toby の移行。従来の状態、優先順、会話復帰、攻撃終了待ちを確認 |
| 16.9.2 | Patrol、Enemy、Companion と標準行動・条件、Role 別の候補一覧。全組み合わせの構造・依存を検証 |
| 16.9.3 | Character Designer の新規作成と Behavior Designer の下書き展開・保存、再読込を実装 |
| 16.9.4 | 生成 API、Studio 有無のビルド、実行テストと手順書を更新 |

### プリセットを継承して登録する

[StateMachinePresets.h](../../ToyKit/include/KitCharacter/StateMachinePresets.h) の各クラスは Build で新しいグラフを組み立てる。標準のまま使う場合はモジュールの RegisterStates に `StateMachine<toy::kit::EnemyStateMachine>("Guard");` と書く。Behavior を変更する場合は次のように Configure を override する。

```cpp
class HeroMachine final : public toy::kit::PlayerStateMachine
{
    void Configure() override
    {
        State("Field").Behavior<HeroField>();
        State("Battle").Lua("Example.Hero.Battle");
    }
};

void Hero::RegisterStates()
{
    StateMachine<HeroMachine>("Hero");
}
```

- HeroField は RegisterBehaviors に登録し、Lua の宣言と実装をゲームに置く。既存の状態を選ぶと遷移と設定値は保持される。新しい Behavior と設定が合わない場合は Parameters で更新する。新しい ID を指定すると状態を追加できる。On で追加した遷移は既存の遷移より後に評価される。Reset は優先される。
- Player は標準で移動、A のジャンプ、L2 のロック、L1 と R1 の切替、B の解除を提供する。攻撃や魔法はゲーム側の Behavior で追加する。[TobyStateMachine](../../Game/OniTaiji/src/Toby.cpp) は既存の条件 ID をコンストラクタで指定し、Field と Battle の実装を C++ で差し替える。
- 巡回は NPC 用の NpcPatrolStateMachine と敵用の PatrolStateMachine を選べる。経路がない場合は待機する。敵用の帰還と仲間の追従には Kit 標準の Lua プリセットを使用する。Enemy と Companion は戦闘設定を持つキャラクターで使用する。
- [Designer の操作](designers/character.md)で展開した JSON は独立したコピー。元のプリセットやゲーム側の Configure の変更は自動反映されない。

16.9.4 の検証では、Toby の生成済み StateGraph が 16.8.5 と一致した。macOS の通常構成 42 件、Studio 無効構成 36 件の CTest、Xcode Debug ビルドが成功した。OpenGL と Vulkan の GameplaySmoke でプリセット選択、追跡、警戒、攻撃開始、死亡、合流を、StarRelaySmoke で既存ゲームの動作を確認した。

## Phase 16.10　C++ の割り当てとキャラクター別 Behavior 差分

CharacterModule の `StateMachine<T>("GraphId").AssignTo("CharacterId")` で割り当てを登録する。割り当てがある場合は Character JSON の stateGraph を省略し、Registry がキャラクター ID から解決する。C++ の指定を最優先し、同じ ID の StateGraphs JSON では構造を置き換えない。割り当てのないキャラクターは Designer で選ぶ。構造の所有者はグラフの定義元で決まる。

| 管理 | 割り当て | 構造・初期状態・遷移・Agent | Behavior とパラメーター |
|---|---|---|---|
| C++ から指定 | C++ 固定 | 閲覧のみ | 個別の差分 |
| Designer で C++ 原本を選択 | 選択可 | 閲覧のみ | 個別の差分 |
| Designer のグラフ | 選択可 | 編集可 | 従来のグラフ保存 |

差分は Studio/BehaviorOverrides/<キャラクターID>.json にバージョンと対象グラフ ID、状態 ID ごとの変更項目だけを保存する。未変更の値は再ビルド後の原本を引き継ぐ。パラメーターの削除は null で表す。構造キー、不明な状態、割り当ての競合は検出する。Lua の保存と外部変更検査も維持する。共有原本を複製せず、他キャラクターに波及させない。C++ 原本をグラフ全体の JSON として保存する旧ルートを廃止する。

| 段階 | 作業と確認 |
|---|---|
| 16.10.1 | 登録・カタログ・本編の解決、差分の生成・適用、構造変更の拒否を実装 |
| 16.10.2 | Designer の割り当て表示と編集制限、差分保存・再読込・原本へ戻す操作を統合 |
| 16.10.3 | Toby の割り当てを C++ に移行。未リンク編集、依存監査と配布、キャラクター複製を対応 |
| 16.10.4 | 通常と Studio 無効のビルド、ゲーム動作、差分の分離・保存・再読込を検証し手順を更新 |

### 16.10 の利用手順

[Toby::RegisterStates](../../Game/OniTaiji/src/Toby.cpp) ではグラフ ID とキャラクター ID に同じ文字列を使う。別名でもよい。一つの原本を共有する場合は AssignTo を続けて指定できる。同じキャラクターの重複指定はエラーになる。

```cpp
StateMachine<TobyStateMachine>("Toby").AssignTo("Toby");
```

CharacterData の stateGraph が空の場合もあるので、本編で ID を参照するときは Registry の GraphId、Designer で設定適用後のグラフを読むときは BehaviorIndex の Effective を使う。割り当てがなく、JSON にも指定がなければ解決時にエラーとなる。登録変更後は未リンクの Designer と配布前監査用に CharacterAPI.json を更新する。

```json
{
  "version": 1,
  "graph": "Toby",
  "states": {
    "Battle": { "implementation": "Lua" }
  }
}
```

状態 ID を変更・削除した際は古い差分を確認する。原本 ID が異なる差分は適用しない。同名の StateGraphs JSON が残っている場合は必要な値を退避して差分に移し、競合ファイルを配布元から外す。配布には使用する差分を含め、Generated は含めない。

## Phase 16.11　Behavior のイベントを Agent の遷移条件にする

Behavior は出来事を通知し、遷移先や復帰方法はグラフで決める。例えば帰還中の敵が到着を知らせたら巡回に戻る。同じ Behavior を休憩に移る敵にも使える。

1. **16.11.1　ToyKit**　C++ の `ctx.Emit("Arrived")` と Lua の `ctx:emit("Arrived")` を同じ個体の次の Agent 判定に渡す。発行時に遷移しない。状態を離れたイベントは破棄し、同名はまとめ、未採用分も判定後に消費する。Reset 優先、同順位はグラフ順、1 回の判定で最大 1 遷移を維持する。
2. **16.11.2　Designer**　C++ の `From("Return").OnEvent("Arrived", "Patrol")` と Designer の Event 入力を同じ condition 値 `Event:Arrived` に変換する。登録済み条件と区別して検証し、Graph と履歴でも名前を表示する。C++ 原本の構造は閲覧専用。イベントは引数なし、名前は英字始まりの英数字と _ およびドットに限定する。
3. **16.11.3　OniTaiji**　Cactoro の Patrol、Battle、Return とグラフを C++ に移す。既存の Kit Action と死亡処理を再利用する。索敵と離脱は観測条件、帰還完了は Behavior イベントとし、両方が同じ Agent に届くことを示す。AssignTo で固定し、専用 Lua とグラフ JSON を撤去する。
4. **16.11.4　検証**　イベントの消費、条件との競合、Lua、保存再読込、Cactoro のゲーム実行と未リンク時の一覧を確認する。Designer 操作と実装の対応をガイドに追記する。

## Phase 16.12　シーンへのイベント配送

- 16.12.1　Self は従来の次回 Agent 判定を維持する。Scene は名前、キャラクター定義 ID、発行時の状態名を値で保管する。生成直後の Enter も受け渡し、シーン未接続のプレビューから本編には送らない。
- 16.12.2　所属シーンごとの EventRouter が全キャラクター更新後に発行順で既存の Signal を呼ぶ。購読先は OnBehaviorEvent(name)。同名でも別個体の通知をまとめない。配送中の追加通知は次回に回し、シーン終了時は未配送分と接続を破棄する。
- 16.12.3　C++ と Lua の発行、名前別の購読、シーン分離、初回 Enter、Self との独立性を検証する。GameFlow への転送は Slot で明示する。Target と Broadcast は対象選択や寿命の仕様が必要になるため今回の対象外。

## Phase 16.13　Target と Broadcast の配送

- Target は発行時の標的の個体 ID を保存する。ロック中はロック対象、それ以外は BehaviorContext の標的を使う。標的不在、破棄、別シーンの場合は破棄し、同じ定義の再出現個体へは転送しない。
- Broadcast は配送時に同じシーンに所属する CharacterRuntime 全員に送る。発行者も含む。両方式とも停止済み、非アクティブ、死亡済みの受信者は除く。
- 全キャラクター更新後に配送し、受信者は次回 Agent 判定で Self と同じイベント条件を評価する。同名通知は一つにまとまり、Scene の Slot や GameFlow への自動転送はない。
- C++ と Lua、初回 Enter、標的の切替・消滅、別シーンと発行元の扱いを検証する。ゲーム固有のボス戦や演出は追加しない。
