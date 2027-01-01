# Action 一覧とプリセットの追加候補

調査時点は main の 5b64d8cb。3 作品の CharacterAPI と [登録処理](../../ToyKit/src/KitCharacter/Actions/RegisterActions.cpp) を照合した。登録されていても、対象、接地、サービス、実行中の別 Action などの条件で要求が拒否される場合がある。

## ToyKit の標準 Action 34 種

表では `ToyKit.` を省略した。「継続」は開始後にハンドルで完了や中断を追えるもの。「要求」は呼び出し時に処理されるもの。移動などは通常、Behavior が毎フレーム要求する。TakeOff や Land のように要求後の高度変化を別の処理が進めるものもある。

| 登録条件 | Action | 処理 | 用途 |
|---|---|---|---|
| 全ロール共通 | `Idle` | 要求 | 待機モーションを再生する |
| 全ロール共通 | `PlayMotion` | 継続 | Animation で割り当てたキーを単発またはループ再生する |
| 全ロール共通 | `SetLight` | 要求 | 指定したキャラクターライトを点灯・消灯する |
| 全ロール共通 | `FaceTarget` | 要求 | 対象の方向を向く。Agent は turnSpeedDegPerSec に従って旋回を続ける |
| 全ロール共通 | `Patrol` | 要求 | 配置した経路を巡回する |
| 全ロール共通 | `Flee` | 要求 | 対象に背を向けて逃げる。Agent は逃走方向との角度差が60度以内で走り出す |
| 全ロール共通 | `Strafe` | 要求 | 対象の周りを横移動する (x の符号が左右) |
| 全ロール共通 | `RunToTarget` | 要求 | 指定した停止距離まで対象に向かって走る |
| 全ロール共通 | `AdjustDistance` | 要求 | 対象との距離を stopDistance まで調整する (speed 指定可) |
| 全ロール共通 | `WalkToOffset` | 要求 | 配置位置からの相対座標へ歩く (Tick) |
| NPC・Enemy・Companion | `ExitStage` | 継続 | ステージ中心から外側へ歩いて退場する (AwayFromCenter) |
| Player | `Move` | 要求 | 入力で移動する |
| Player | `Jump` | 要求 | ジャンプする |
| Player | `LockTarget` | 要求 | 候補から対象をロックする |
| Player | `SelectTarget` | 要求 | L1 / R1 で対象を選択・切り替え |
| Player | `ReleaseTarget` | 要求 | ロックを解除する |
| 戦闘設定のある Player・Enemy・Companion | `Melee` | 継続 | 割り当てた攻撃モーションで近接攻撃する |
| Enemy・Companion | `Alert` | 要求 | 対象を警戒する |
| Enemy・Companion | `Observe` | 要求 | 対象に向き直り様子を見る |
| Enemy・Companion | `Chase` | 要求 | 近接攻撃の間合いまで追う |
| Enemy・Companion | `Retreat` | 要求 | 戦闘対象から離脱する |
| Enemy・Companion | `ReturnHome` | 要求 | 出現地点に戻る |
| Companion | `FollowLeader` | 要求 | リーダーの停止距離まで走る |
| Enemy・Companion で rush を設定 | `Rush` | 継続 | 対象に突進し、最初の命中で攻撃判定を閉じる |
| Enemy・Companion で projectileAttack を設定 | `BeginAim` | 要求 | 射撃の構えに入る。空中射撃では離陸する |
| Enemy・Companion で projectileAttack を設定 | `Aim` | 要求 | 射撃位置で対象を向く |
| Enemy・Companion で projectileAttack を設定 | `SeekShotPath` | 要求 | 射線が遮られたら横移動する |
| Enemy・Companion で projectileAttack を設定 | `ProjectileAttack` | 継続 | 攻撃モーションに合わせて対象へ投射物を発射する |
| Enemy・Companion で projectileAttack を設定 | `WaitForShot` | 要求 | 再使用待ちまたは着地硬直中に対象を向く |
| Enemy・Companion で projectileAttack を設定 | `EndAim` | 要求 | 射撃の構えを解く。空中射撃では着地する |
| Enemy・Companion で flight を設定 | `TakeOff` | 要求 | 地表から指定高度へ上昇する |
| Enemy・Companion で flight を設定 | `Hover` | 要求 | 滞空しながら対象へ向き直る |
| Enemy・Companion で flight を設定 | `Glide` | 要求 | 高度を維持して横へ滑空する |
| Enemy・Companion で flight を設定 | `Land` | 要求 | 足元の支持面まで降下する |

### 似た Action の使い分け

- 距離を指定して近づくなら RunToTarget、戦闘設定の間合いまで追うなら Chase。近すぎるときに下がる動きも含めるなら AdjustDistance。
- Flee は背を向けて逃げ、Retreat は戦闘時の離脱速度を使う。Strafe は相手の周囲を横移動する。
- WalkToOffset の基準は配置地点。任意のワールド座標や動く目標の横に到着する指示とは異なる。
- Patrol はシーン側の Patrol サービスを使う。射撃補助は [AimActions](../../ToyKit/src/KitCharacter/Actions/AimActions.cpp) が地上・空中に応じて既存の行動を組み合わせる。
- BasicMelee、Pursue、Regroup、Watch などは Action を選択する Behavior。Idle、Patrol、ExitStage のように両方に同名の ID がある。

## キャラクターの技定義から登録するもの

[桃太郎の定義](../../Game/OniTaiji/KitGear/Characters/Momotaro.json) では次の 3 件を使用する。Melee は上の 34 種にも含まれる。ほかの 2 件はキャラクターに技を設定したときに使える。Heal も ToyKit の技種別で、要求 ID は作品が決める。

| 要求 ID | キー | 役割 |
|---|---|---|
| `ToyKit.Melee` | attack | 標準近接攻撃に技の設定と演出を適用 |
| `ToyKit.FireProjectile` | shoot | プレイヤーの飛翔体発射。AI の ProjectileAttack と登録条件が違う |
| `OniTaiji.Momotaro.Heal` | cast | プレイヤーの回復 |

## 作品モジュールが登録する固有 Action 16 種

### 猿吉

- `OniTaiji.TripleThrust`　猿吉が正面を三度突く
- `OniTaiji.SpinSweep`　猿吉が棒を回して薙ぎ払う
- `OniTaiji.Overhead`　猿吉が一歩踏み込み棒を振り下ろす

### 羅刹丸

- `OniTaiji.Roar`　羅刹丸が咆哮する
- `OniTaiji.FuryCombo`　羅刹丸が三連撃を放つ
- `OniTaiji.LeapSmash`　羅刹丸が跳び込んで金棒を叩きつける
- `OniTaiji.Sweep`　羅刹丸が金棒を横に薙ぐ
- `OniTaiji.OverheadSmash`　羅刹丸が金棒を振り下ろす

### 禍影

- `OniTaiji.BlackFireball`　黒炎弾　横へかわそう！
- `OniTaiji.ShadowDrain`　吸命　緑の三方向弾に当たると禍影が回復！
- `OniTaiji.ShadowEcho`　残響　青い三連弾が狙った場所へ戻るな！
- `OniTaiji.ShadowCurse`　呪印　放射弾の隙間へ！　当たると草原の桃を4秒封印

### Calamity

- `OniTaiji.WingVolley`　六枚の翼から左右一対ずつ赤い刃を放つ
- `OniTaiji.CoreBeam`　胸の核から予告線に沿って紅蓮砲を放つ

### StarRelay

- `StarRelay.Magnet`　磁石と無敵を発動する

### StarRelayGear

- `StarRelayGear.Magnet`　磁石と無敵を発動する

猿吉の TripleThrust と SpinSweep は仲間版も使用する。作品の登録一覧に載ることと、任意のキャラクターで開始できることは別。

## 次に追加する候補

以下は提案。現行の呼び出し ID と区別するため、候補名には名前空間を付けていない。

| 優先 | 候補 | 実装先と設定 | 最初の確認対象 |
|---|---|---|---|
| 1 | Melee の複数技対応 | 近接技ごとに motion キーを選択し、省略時は attack。射程、踏み込み、判定区間、終了後の復帰を共通処理に渡す | 猿吉の TripleThrust と SpinSweep を敵・仲間で比較 |
| 2 | MoveTo | 目的地と到着半径、速度、タイムアウトを受ける継続 Action。到着・経路遮断・中断を区別する | NPC の指定位置への移動。歩行の計算は WalkToOffset と共有 |
| 3 | Dodge | 方向・距離・時間を指定する回避。衝突時の停止、被弾中断、再使用待ちを定義。無敵時間は任意 | 桃太郎のロックオン中の横回避と敵の後退回避 |
| 4 | Guard | 構え・維持・解除と防御成功を管理。方向と軽減率は戦闘処理、構える判断は Behavior が担当 | 正面と背面、ガード中の死亡や会話への切り替え |
| 5 | 詠唱と発射の共通化 | 予告、照準固定、発射、硬直の開始・中断を共有。弾道や命中時の特殊効果は作品側に残す | 禍影の 4 術と Calamity の攻撃予告 |

### まず近接技から始める理由

[BossActions.h](../../Game/OniTaiji/src/BossActions.h) はモデル内の名前でクリップを探し、対応する HitWindow を参照する。現在の Player の近接技は複数の要求 ID を持てても、[MeleeAction](../../ToyKit/src/KitCharacter/Actions/MeleeAction.cpp) が共通の attack を選ぶ。技ごとのモーション選択を加えると、共通テーブルを使って一つの実装から異なる技を登録できる。

最初は既存 ID を維持し、猿吉の 2 技で判定の回数・時刻、割り込み、仲間時の挙動を比較する。LeapSmash の対象管理や Roar の判定なし演出まで最初から一般化しない。キャラクター、技、判定区間のいずれかが欠ければ Designer で原因を表示する。

### 既存機能で組み立てる候補

お辞儀、会話、勝利ポーズは PlayMotion のキーを選ぶ設定例にする。ランダム徘徊は [Bunny の例](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Bunny_Roam.lua) のように、目標選択と休憩を Behavior に置く。攻撃の選択順やコンボ分岐も Behavior に置き、一つの技の発動と中断を Action に持たせる。
