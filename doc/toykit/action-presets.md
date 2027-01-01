# Action プリセット一覧と設定例

Character v17。3 作品の CharacterAPI と [登録処理](../../ToyKit/src/KitCharacter/Actions/RegisterActions.cpp) を照合した。登録されていても、対象、接地、サービス、実行中の別 Action などの条件で要求が拒否される場合がある。

共通プリセットは47種。標準41種に、個体定義から登録する FireProjectile、Heal、Cast、LeapAttack、ApplyEffect、AreaAttack が加わる。Melee と PlayMotion は固定技の形でも使える。[実装計画と検証方針](action-presets-roadmap.md)も参照。

## ToyKit の標準 Action 41 種

表では `ToyKit.` を省略した。「継続」は開始後にハンドルで完了や中断を追えるもの。「要求」は呼び出し時に処理されるもの。移動などは通常、Behavior が毎フレーム要求する。TakeOff や Land のように要求後の高度変化を別の処理が進めるものもある。

| 登録条件 | Action | 処理 | 用途 |
|---|---|---|---|
| 全ロール共通 | `Wait` | 継続 | 移動チャンネルを占有せず指定秒数だけ待つ |
| Player・NPC・Enemy・Companion | `MoveToTarget` | 継続 | 開始時に指定した個体を追い、停止距離に入ると完了 |
| Player・NPC・Enemy・Companion | `Orbit` | 継続 | 指定時間だけ対象を周回する。壁で反転可能 |
| Player | `Interact` | 要求 | シーンの InteractionList で最寄りの操作を実行する |
| 全ロール共通 | `Idle` | 要求 | 待機モーションを再生する |
| 全ロール共通 | `PlayMotion` | 継続 | Animation で割り当てたキーを単発またはループ再生する |
| 全ロール共通 | `SetLight` | 要求 | 指定したキャラクターライトを点灯・消灯する |
| 全ロール共通 | `FaceTarget` | 要求 | 対象の方向を向く。Agent は turnSpeedDegPerSec に従って旋回を続ける |
| 全ロール共通 | `Patrol` | 要求 | 配置した経路を巡回する |
| 全ロール共通 | `Flee` | 要求 | 対象に背を向けて逃げる。Agent は逃走方向との角度差が60度以内で走り出す |
| 全ロール共通 | `Strafe` | 要求 | 対象の周りを横移動する (x の符号が左右) |
| 全ロール共通 | `RunToTarget` | 要求 | 指定した停止距離まで対象に向かって走る |
| 全ロール共通 | `AdjustDistance` | 要求 | 対象との距離を stopDistance まで調整する (speed 指定可) |
| Player・NPC・Enemy・Companion | [Guard](guard.md) | 継続 | 正面からの攻撃を軽減する。手動解除または時間指定 |
| Player・NPC・Enemy・Companion | [Dodge](dodge.md) | 継続 | 正面を保ち、右・前を基準に指定方向へ地上回避する |
| Player・NPC・Enemy・Companion | [MoveTo](move-to.md) | 継続 | ワールド座標へ地上移動し、到着・停滞・時間切れを通知する |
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
- Patrol はシーン側の Patrol サービスを使う。射撃補助は [AimActions](../../ToyKit/src/KitCharacter/Actions/Targeting/AimActions.cpp) が地上・空中に応じて既存の行動を組み合わせる。
- BasicMelee、Pursue、Regroup、Watch などは Action を選択する Behavior。Idle、Patrol、ExitStage のように両方に同名の ID がある。

## キャラクターの技定義から登録するもの

[桃太郎の定義](../../Game/OniTaiji/KitGear/Characters/Momotaro.json) では次の 3 件を使用する。Melee は上の 41 種にも含まれる。ほかの 2 件はキャラクターに技を設定したときに使える。Heal も ToyKit の技種別で、要求 ID は作品が決める。

| 要求 ID | キー | 役割 |
|---|---|---|
| `ToyKit.Melee` | attack | 標準近接攻撃に技の設定と演出を適用 |
| `ToyKit.FireProjectile` | shoot | プレイヤーの飛翔体発射。AI の ProjectileAttack と登録条件が違う |
| `OniTaiji.Momotaro.Heal` | cast | プレイヤーの回復 |

[猿吉](../../Game/OniTaiji/KitGear/Characters/Sarukichi.json) と仲間版は Melee の設定に `timingSource` として `HitWindows` を指定する。

- `OniTaiji.TripleThrust`　猿吉が正面を三度突く
- `OniTaiji.SpinSweep`　猿吉が棒を回して薙ぎ払う

### [Melee の踏み込みと連撃](melee-extension.md)

以下の4技は本人の motions.custom と combat.windows を使う。猿吉の Overhead は最大 1 m 前進し、攻撃後も前進した位置に残る。羅刹丸の3技はその場で攻撃する。

- `OniTaiji.Overhead`　猿吉が一歩踏み込み棒を振り下ろす
- `OniTaiji.FuryCombo`　羅刹丸が三連撃を放つ
- `OniTaiji.Sweep`　羅刹丸が金棒を横に薙ぐ
- `OniTaiji.OverheadSmash`　羅刹丸が金棒を振り下ろす

## [Cast](cast.md) を使う個体別 Action 6 種

Cast は各キャラクターの actionDefinitions に ID を指定する。標準の直進弾は ToyKit.Projectile、以下の技の発射効果は鬼退治の作品モジュールが提供する。

### 禍影

- `OniTaiji.BlackFireball`　黒炎弾　横へかわそう！
- `OniTaiji.ShadowDrain`　吸命　緑の三方向弾に当たると禍影が回復！
- `OniTaiji.ShadowEcho`　残響　青い三連弾が狙った場所へ戻るな！
- `OniTaiji.ShadowCurse`　呪印　放射弾の隙間へ！　当たると草原の桃を4秒封印

### Calamity

- `OniTaiji.WingVolley`　六枚の翼から左右一対ずつ赤い刃を放つ
- `OniTaiji.CoreBeam`　胸の核から予告線に沿って紅蓮砲を放つ

## [LeapAttack](leap-attack.md) を使う個体別 Action

- `OniTaiji.LeapSmash`　羅刹丸が狙った対象を予告し、開始時の方向へ最大 3 m 踏み込んで金棒を叩きつける。射程は 7 m。

## [PlayMotion](play-motion-roar.md) を使う個体別 Action

空設定では要求時に name を渡す。固定時は motion と mode を指定し、ID だけで要求する。Normal は単発・ループとブレンドに対応する。

- `OniTaiji.Roar`　羅刹丸が対象を向き、TargetedAttack で接触判定を出さずに咆哮する。

## 待機・接近・周回・操作

```lua
-- 待機と接近を並行させ、各ハンドルで終了を確認する。
local waitResult, waitHandle = ctx:request("ToyKit.Wait", {duration=0.5})
local moveResult, moveHandle = ctx:request("ToyKit.MoveToTarget", {speed=3, stopDistance=1, timeout=8})
```

- Wait は既定1秒。0秒は次回更新で完了する。別の移動と並行できる。
- MoveToTarget は MoveTo と同じ地上経路検査を使い、毎更新で対象の位置を取得する。既定は秒速2、停止距離0.2、時間切れ10秒。高低差1を超える場合は到着扱いにしない。座標指定は受け付けない。
- `ctx:request("ToyKit.Orbit", {duration=1, speed=2, side=1, radius=0, reverse=true})` は既定値の例。side は ±1、半径0は現在距離を維持する。両側が塞がれたら失敗する。猿吉と禍影は時間中も追跡や詠唱に切り替えるため毎フレームの Strafe を維持した。
- Interact はシーンが共有所有する InteractionList を CharacterRegistry::BindInteractions で接続する。入力の立ち上がりで一度だけ要求する。一覧が失効した場合も拒否する。

## ApplyEffect と作品別サービス

プレイヤーの actionDefinitions に effect と description を持つ ApplyEffect を追加する。StarRelay の [Toby](../../Game/StarRelay/Scenes/RunScene.cpp) と [Gear 版](../../Game/StarRelayGear/KitGear/Characters/Toby.json) は各作品の Magnet ID から StarRelay.Pulse を呼ぶ。持続1.5秒と再使用待ち5秒はシーンが管理する。3作品に専用のネイティブ Action 登録はない。

C++ のみの個体は CharacterRegistry::nativeCharacters に定義生成関数を登録する。API 生成時に装備を取得し、Lua 補完と Behavior 監査に反映する。未装備のキャラクターには公開しない。

## AreaAttack と戦闘用 Heal

Character Designer の Actions に追加する固定技。下記は actionDefinitions の記入例。motion はその個体に割り当てたキーに合わせる。

```json
[
  {
    "id": "Example.Quake",
    "preset": "AreaAttack",
    "settings": {
      "motion": "attack", "radius": 3, "height": 1.5,
      "activation": 0.5, "damage": 10, "atTarget": true
    }
  },
  {
    "id": "Example.Aid",
    "preset": "Heal",
    "settings": {
      "target": "Area", "motion": "cast", "range": 5, "height": 1.5,
      "activation": 0.3, "resource": "MP", "cost": 8, "cooldown": 2,
      "effects": [{"type": "HealHP", "amount": 10}]
    }
  }
]
```

- activation はモーションの進行率で0以上1未満。開始から発動までが予告、残りが硬直となる。AreaAttack の中心は開始時の自身、または atTarget が true の場合は対象の開始位置。InspectArea は予告中だけ中心と半径を返す。描画は作品側が担当する。
- 円柱内の有効な身体コライダーを検索し、高低差と水平距離を検査する。同じ個体への適用は一度だけ。攻撃は敵陣営、回復は味方陣営が対象。
- Heal の戦闘用 target は Self、Ally、Area。Ally は指定した味方、仲間が敵を注視中ならリーダーを対象とする。Area は自身を含む。発動時に回復余地を再確認し、成功した場合だけ共有リソースを一度消費する。無料の場合は resource、cost、cooldown を省略できる。既存のメニュー対応スキルは Player actions で設定する。
