# Lua API の棚卸しと ToyKit・ゲームの分担案

現在の StateBehavior は [Lua API リファレンス](lua-api-reference.md) を参照してください。

この文書は旧設計の記録。現在はゲーム固有の関数を `self.game` にのみ登録し、旧 `self:` 名への転送は廃止している。Phase 14.0.5 で [Toby](../examples/onitaiji-player.md) は C++ に統一し、以下の Player 専用 Lua API を廃止した。

Phase 7 で追加した登録方法と Studio の使い方は [API 登録手順](lua-behavior.md) を参照。以下の棚卸しの対象は Phase 6（4596fafe）。前半は実装済みの契約、後半は提案。Phase 6 時点の Lua 選択は NPC 専用。Phase 8.7 では Player の状態にも Lua を指定できる。[実装の振り返りと次の開発計画](behavior-roadmap.md) を参照。

**提案の要点**　呼び出しの手順と共通のキャラクター操作を ToyKit に置く。技の種類、消費ルール、演出の生成はゲームに置く。Lua の既存の呼び方を保ち、最初に C++ の境界を整理する。

## Phase 7 の実装状況

- ToyKit 標準は 20 メソッド。移動・入力・対象操作、ヒットストップと音の要求、通知、Lua の保護呼び出しと値の変換を担当する。
- `PlayerScript.h` が Player 初期設定、MP 回復、技の表の検査、火球と回復演出の要求、ゲーム API の登録を担当する。ゲーム側に Lua の C API は不要。
- OniTaiji の `PlayerAPI()` は `fireBall`、`spawnProjectile`、`playEffect` を登録する。後者 2 つの旧 `self:` 名はこの登録を渡した個体だけで有効。旧名と新名は同じ関数を参照する。
- C++ の呼び出し側は旧 `LuaBehavior` の固有メソッドを `onitaiji::ReadPlayerSettings`、`onitaiji::PlanAttack`、`onitaiji::MpRegen` に置き換え、先頭にスクリプトを渡す。弾と演出は `onitaiji::Effects(response)` で参照する。

## Phase 6 時点の公開面

### 実行環境とデータ

- [LuaEngine.cpp](../../ToyKit/src/KitScript/LuaEngine.cpp) は基本関数の一部、`math`、`string`、`table`、`utf8` を開く。`print(...)` はログに出力する。`dofile`、`loadfile`、`load`、`collectgarbage`、`setmetatable`、`pcall`、`xpcall`、`warn` は無効。`io`、`os`、`debug`、`package`、`coroutine` は開かない。実行時に命令数フックを設定する。
- ファイル実行時の `require("Name")` はエントリと同じフォルダの `Name.lua` を読む。英数字と _ の 1〜128 文字。戻り値はテーブル。環境ごとにキャッシュし循環参照を検出する。
- `self` は個体ごとのテーブル。任意の状態を保持できる。NPC では `self.idleClip`、`self.walkClip` が設定される。標準のメソッド名を上書きしないこと。
- `parameters` はゲームコードからも参照できる Lua のグローバルテーブル。現在の [NPC 生成処理](../../ToyKit/src/KitCharacter/Routines.cpp) は Character JSON の `behavior.parameters` から、宣言済みの数値だけをファイル実行後、`onStart` 前に上書きする。Studio が編集欄を生成する形式は [Lua 入門](designers/character.md) を参照。
- 構文検査、ログ表示、`self` の検査、一時停止、ステップ、依存ファイル監視、再読み込みはホスト側の開発機能。Lua から呼ぶメソッドには含めない。

### self の全 22 メソッド

[LuaBehavior.cpp](../../ToyKit/src/KitScript/LuaBehavior.cpp) は全個体に同じメソッドを登録する。表では `self:` を省略。右端は提案する担当。

| 現行メソッド | 現在の有効範囲と意味 | 担当案 |
|---|---|---|
| `distanceToTarget()`、`lookAtTarget()` | C++ が渡した対象との XZ 距離と旋回。対象なしでは距離は値なし、旋回は何もしない。Player のロック対象と自動では同期しない | ToyKit 対象操作 |
| `moveForward(speed)`、`stop()` | `onUpdate` 内の最後の速度を XZ 移動に使う。負で後退。毎回リセット | ToyKit 移動 |
| `playAnimation(clip)` | 非負のクリップ番号で即時再生 | ToyKit アニメーション |
| `pressed(button)`、`down(button)` | 直近に渡された入力の押下瞬間と押下中。入力更新を受けない個体では操作に使えない | ToyKit 入力 |
| `isMovable()`、`isMoving()`、`isAirborne()`、`isTargetLocked()`、`isHitStopping()` | `ReadPlayerInput` 経由の `onInput` 限定。開始時点の状態。空中判定は上下速度が非ゼロ | ToyKit Player 操作 |
| `jump()`、`playMotion(name)` | 同上。成功後に適用。行動不能時・ヒットストップ中は抑止 | ToyKit Player 操作 |
| `tryLockOnTarget()`、`selectPrevTarget()`、`selectNextTarget()`、`releaseTarget()` | 同上。予約なので結果は次回の入力で確認。解除はヒットストップ中も処理 | ToyKit ロック操作 |
| `hitStop(seconds)`、`playSound(name, volume?)` | `Notify` 中の要求。秒数は非負、音量は 0〜1、既定 1。OniTaiji の `React` が反映 | ToyKit 要求形式、ゲームが許可・実行 |
| `spawnProjectile(name, speed, damage)`、`playEffect(name)` | `Notify` 中の要求。速度は正、ダメージは非負整数。現在はそれぞれ `onFire` と `onHeal` でだけ消費 | ゲーム拡張。既存名は互換用 |

ボタンは `A B X Y L1 L2 R1 R2 Start Select DPadUp DPadDown DPadLeft DPadRight Up Left Down Right`。
モーションは [PlayerMotionBindings](../../ToyKit/include/KitCharacter/Control/PlayerControlDesc.h) の `idle run jump lockOnMove attack hitReact death`。`playMotion("attack")` だけでは攻撃判定は出ない。

### 現行の 16 コールバック

先頭引数はすべて `self`。表では省略。`Notify` は任意名を渡せるため、件数は現在の呼び出し元を対象にしたもの。

| コールバック | 引数・戻り値・実行条件 | 担当案 |
|---|---|---|
| `onStart()`、`onUpdate(dt)` | 初期化と更新。dt は秒。NPC は少なくとも一方が必要 | ToyKit 基本 |
| `onInput()` | アクション文字列か nil。OniTaiji は `slash fire heal release` を解釈。nil は要求なし。未定義・失敗時は既定操作 | ToyKit 入力、文字列の意味はゲーム |
| `onPlayerStart()` | `{maxMp, animationSpeed}` を返す。各値は正 | Player 初期化の時点は ToyKit、設定形式はゲーム |
| `onAttack(action, stats)` | 技の設定表、または false で見送り。下記参照 | ゲーム |
| `onMpRegen(dt, mp, maxMp)` | 生存中の今回の加算量 | ゲーム |
| `onAttackActive(clip)` | 判定開始。false で待機中の魔法を中止。MP は返さない | ToyKit 通知、キャンセルの意味はゲーム |
| `onAttackHit(damage, remainingHp)`、`onAttackReceived(damage)`、`onDefeated()` | 命中、被弾、自分の敗北。現在は OniTaiji が接続 | ToyKit 戦闘通知を選択して接続 |
| `onSlash()`、`onFireCast()`、`onHealCast()`、`onProjectileHit()` | 斬撃、詠唱開始、弾の命中 | ゲーム |
| `onFire()`、`onHeal(amount)` | false で火球生成または回復の光を抑止。回復量は要求値で、HP は通知前に上限まで適用済み | ゲーム |

`stats` は `hp maxHp mp maxMp magicReady` のコピー。技の表は `hitStart hitEnd range approach clip trail mpCost cooldown heal`。省略時は技別の既定値。詳細は [OniTaiji の操作](lua-behavior.md) を参照。
`Notify` の応答は音、ヒットストップ、弾、エフェクトを各 1 件だけ持つ。同種は最後の要求が残る。false は一律の取り消しではなく、呼び出し側が `proceed` を確認する箇所だけに効く。

## 設計案

### 境界を決める基準

1. ゲーム名・技名・素材名を知らずに結果まで定義できる操作は ToyKit 標準にする。入力と戦闘は必要な個体にだけ接続する。
2. ゲームが決める値の意味を標準に持ち込まない。例えば `ResourcePool` や `Cooldown` の計算は再利用できるが、MP を持つか、火球と回復で待ち時間を共有するかはゲームが決める。
3. 複数のゲームで実際に同じ契約が必要になった段階で標準化する。初期段階では汎用の技定義言語やイベントバスを追加しない。

### C++ の責務と依存方向

| 配置案 | 残す・移すもの |
|---|---|
| ToyKit / LuaEngine | VM、読み込み、実行制限、エラー、依存追跡。ゲームの型を参照しない |
| ToyKit / LuaBehavior | `self` の寿命、対象ハンドル、基本操作、引数・戻り値の検査、パラメータ、プレビュー。ゲーム固有の構造体を外す |
| ToyKit / Player 操作・戦闘通知 | [ReadPlayerInput](../../ToyKit/include/KitScript/LuaBehavior.h) の状態取得と要求適用、共通 Signal の値コピー。通知は明示的に接続し、既存のゲーム側接続と二重発火させない |
| OniTaiji / PlayerScript.h | `PlayerSettings`、`CombatState`、`AttackPlan`、`ReadPlayerSettings`、`PlanAttack`、`MpRegen` の固有項目と Lua 変換。技名、詠唱イベント、弾と回復演出の要求を所有 |
| OniTaiji / `PlayerActions.h`・[Toby.cpp](../../Game/OniTaiji/src/Toby.cpp) | 技の既定値、MP 再確認、実行順、死亡時のキャンセル、素材の許可リスト、Actor 生成。既存の実行処理を再利用 |
| Studio | 標準の利用条件とゲームが提供する機能の一覧を表示。ゲーム未接続時は対応外の機能を明示。OniTaiji の実装をリンクしない |

依存は Game → ToyKit、Studio → ToyKit。ゲームが Behavior の生成時に必要な操作と拡張を渡す。Lua からゲームや C++ の生ポインタは見えない。

### 技の設定の移行

技のフィールドが増えても ToyKit の変更が不要になるように、`AttackPlan` と `PlanAttack` をゲーム側に移した。ToyKit の `Call` が `self` の追加、保護呼び出し、命令上限とスタック復元を担当する。引数はコピーし、戻り値は読み取り関数の中だけ参照できる。

- 呼び出し結果は「未定義」「成功」「失敗」を区別する。成功時の false は正当な技の見送り。未定義なら既定値を使い、失敗ならエラーを記録してスクリプトを停止し既定値を使う。読み取り途中の値は適用しない。
- 例として火球は `onInput → "fire" → 対象確認 → onAttack → MP 確認・消費 → onFireCast → onAttackActive → onFire → 生成` と進む。ToyKit は入力と通知を運び、OniTaiji がこの順序と生成物を決める。`FireBall`、`Heal`、音名 `Attack Shake Hit Cast FireCast` はゲーム側で解決する。

### Lua 側の互換性と診断

- 標準操作は `self:jump()` などの既存名を維持する。新しいゲーム専用メソッドは `self.game:...` に集約する案。例として `self.game:spawnProjectile("FireBall", 25, 6)` を OniTaiji が登録し、従来の `self:spawnProjectile(...)` も同じ処理に転送する。既存のコールバック名とモジュール構成は維持する。
- 役割だけで利用可否を決めず、「入力が渡される」「対象を持てる」「ゲームが演出を実装する」といった条件を登録時に宣言する。各メソッドの名前、引数、使用可能なコールバック、実装元を同じ定義にまとめ、Studio のヘルプにも使う。
- 例として NPC の `onUpdate` で `jump` を呼ぶと、Player の `onInput` 専用と行番号付きで示す。`onAttackHit` で弾を要求しても現在は消費されないため、移行中は警告する。対象の一時不在は正常な状態として今の扱いを保つ。
- NPC の実行エラー時の停止、再読み込み失敗時の旧環境維持、OniTaiji の既定操作への復帰は別々に扱う。Studio のプレビューではゲームの副作用を実行できない場合、要求の記録と実際の生成を区別する。

### Phase 7 の決定事項　登録情報をスクリプト仕様書にする

Lua 作者が C++ を読まずに、イベントを選び、値を取得し、処理を書き、結果を確認できることを完了条件にする。公開窓口を LuaAPIRegistry に集約する。ゲーム側は実装と説明を同じ場所で登録し、Lua のスタックを操作しない。

| 登録対象 | Lua 作者が必要とする情報 |
|---|---|
| Function | 呼び方、引数名と型、戻り値、使用条件、副作用、使用例 |
| Event | 発火条件、引数、返す値と省略時の挙動、関数の雛形 |
| Property | 型、読み取り元、有効な役割 |
| Enum | ボタンやモーションなどの許可値 |
| Parameter | Lua ファイルの宣言から得た名前、型、既定値と個体ごとの上書き |

- 標準は `self:`、ゲーム拡張は `self.game:`。ゲームごとに明示的に登録し、実装は個体の寿命に合わせて結び付ける。未登録名の呼び出し、重複、引数の型違い、利用条件違反は診断する。
- 呼び出し中の状態は個体ごとに保持する。イベント名とメソッドの使用条件を照合し、C++ の例外を Lua エラーに変換する。スクリプトにはポインタを公開しない。
- Studio と実行側は同じ登録定義を参照する。名前・型・説明だけを表示する場合はゲームの Actor を生成しない。実行できない機能をプレビューで利用可能と表示しない。
- 最初の縦断テストは、C++ のゲーム関数を登録し、イベント内から呼び、戻り値を self に保持する例とする。既存の NPC と OniTaiji の操作を回帰テストする。Player の Designer 対応は保留。

### 登録基盤を使った段階的な移行

1. **契約をテストで固定**　22 メソッドと実際の登録名を照合。`onInput` の nil と未定義、`onAttack` の false と不正な表、`onHeal` の false と HP 回復、同種の要求の上書きを検証する。
2. **技の変換を移す**　上記の呼び出し境界を `onAttack` だけで検証し、成功後に Player 初期設定と MP 回復を移す。既存の Player 用 Lua 4 ファイルは変更せず、消費量・発動フレーム・キャンセルが一致すること。
3. **操作と演出を分離**　入力、対象、戦闘通知を選択可能にし、ゲーム専用の演出要求を移す。通常 NPC がゲーム拡張なしで動き、OniTaiji の音と弾が二重発火しないこと。
4. **Studio で可視化**　登録済み API と使用条件を表示し、未接続の機能を診断する。Player のスクリプト選択対応はこの設計の範囲外。

各段階で LuaEngineTests、BehaviorTests、CharacterDesignerTests、OniTaiji のゲームテストと GameplaySmoke を確認する。最初の変更では Lua の改名、Character JSON の変更、Player の選択 UI 追加を行わない。
