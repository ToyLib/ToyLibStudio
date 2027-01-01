# 標準 Lua Behavior ライブラリ

初めて作る方は [はじめての Behavior 制作](behavior-guide.md) で、プリセットの試し方から Lua の改造まで順に練習できます。

[Character Designer](designers/character.md#プリセットを試す) で State を選び、**Behavior → Preset** の候補一覧を開く。各行の **[Lua]** が標準スクリプト。**[C++]** は登録済みの C++ 実装を示す。

- 名前や用途で探すときは、検索欄に日本語の表示名、ID、説明、利用条件、カテゴリ、タグ、必要な Action の一部を入力する。英字の大文字と小文字は区別しない。半角スペースで区切ると、すべての語を含む候補に絞り込める。
- **All categories** と **All tags** からそれぞれ1つ選べる。例えば **Personality** と **Animal** で絞り、さらに `後ずさり` と入力すると **Shy** が残る。**Clear** で検索条件をすべて解除する。
- 候補にマウスを置くと、説明、利用条件、必要な Action を確認できる。選択中のキャラクターで利用できない候補は灰色で表示され、マウスを置くと理由が分かる。対象や経路の有無は実行時の設定に依存する。
- 検索中は現在の割り当てが維持される。候補を選ぶと下書きに反映される。**State parameters** で値を調整し、**Play** で確認する。独自の判断を加えるときは **Preset options → Convert to Lua** で作品側に複製する。複製後も [Lua Utilities](lua-utilities.md) の参照は維持される。

**Action bindings** で、選んだ State の動作を差し替えられる。例えば `StrafeAndAttack` の `attack` には、キャラクターが持つ `Melee` の技を割り当てる。**Reset** でその欄を、**Reset All** ですべての欄を既定に戻す。実装言語を切り替えたり Lua に複製したりしても割り当ては維持される。[定義と実行の仕組み](behavior-foundation.md) も参照。

## 平常時の行動を設定する

- **PatrolOrWatch** は入場時に一度待機する。配置に経路があれば巡回を優先する。経路のない配置では、対象が見えたときだけ振り向く。
- **WanderAndFlee** は出現地点を中心に徘徊する。停止距離内では徘徊タイマーを進めない。視認時に再逃走距離以内なら逃げ、それ以外では通常時 70%、負傷時 95% の確率で逃げる。逃走後に一度観察し、安全距離を超えたら帰還する。被弾による戦闘開始は StateGraph 側で設定する。
- **IdleVariation** は Character Designer で固定の PlayMotion を通常再生・ループなしで作り、**Action bindings** の variationA〜D に割り当てる。空欄を飛ばし、すべて空なら通常待機になる。選択方法は往復（0）、順番（1）、ランダム（2）。初回を抽選でき、ランダム時は同じ枠の連続選択を避けられる。通常待機中に相手を向くには watchTarget を有効にする。
- **ReturnHome** は **Self signals** で arrived に任意の通知を設定できる。移動要求後、水平距離が arrivalDistance（既定 0.1 m）以内なら更新ごとに通知する。通知を受けて別の State へ遷移する構成を推奨する。未設定のときは通知しない。

## プリセット一覧

名前から Lua、設定から既定値と入力範囲を定義した JSON を開ける。各 ID には `ToyKit.Preset.`、表中の Action には `ToyKit.` が付く。例えば `ToyKit.Preset.Flee` が判断し、`ToyKit.Flee` が移動を実行する。

### Basic — 基本動作

| 名前 | 動作と利用条件 | 必要な Action | タグ |
|---|---|---|---|
| [Idle](../../ToyKit/Assets/Behaviors/Idle.lua) · [設定](../../ToyKit/Assets/Behaviors/Idle.json) | 待機する。対象・経路は不要。 | `Idle` | Idle, Animation |
| [Wander](../../ToyKit/Assets/Behaviors/Wander.lua) · [設定](../../ToyKit/Assets/Behaviors/Wander.json) | 出現地点を中心に徘徊する。対象・経路は不要。 | `Idle`, `WalkToOffset` | Movement, Random, Home |
| [Patrol](../../ToyKit/Assets/Behaviors/Patrol.lua) · [設定](../../ToyKit/Assets/Behaviors/Patrol.json) | Layout の巡回グループを順に歩く。経路がなければ待機する。 | `Idle`, `Patrol` | Movement, Route |
| [PatrolOrWatch](../../ToyKit/Assets/Behaviors/PatrolOrWatch.lua) · [設定](../../ToyKit/Assets/Behaviors/PatrolOrWatch.json) | 経路があれば巡回、なければ注視する。 | `Idle`, `Patrol`, `FaceTarget` | Patrol, Watch, NPC |
| [WanderAndFlee](../../ToyKit/Assets/Behaviors/WanderAndFlee.lua) · [設定](../../ToyKit/Assets/Behaviors/WanderAndFlee.json) | 徘徊中の警戒・逃走・観察・帰還を切り替える。 | `Idle`, `WalkToOffset`, `Alert`, `Flee`, `Observe`, `ReturnHome` | Animal, Wander, Flee |
| [IdleVariation](../../ToyKit/Assets/Behaviors/IdleVariation.lua) · [設定](../../ToyKit/Assets/Behaviors/IdleVariation.json) | 待機中に最大4種類のしぐさを再生する。 | `Idle`, `FaceTarget`, 固定 `PlayMotion` | Motion, Idle |
| [ReturnHome](../../ToyKit/Assets/Behaviors/ReturnHome.lua) · [設定](../../ToyKit/Assets/Behaviors/ReturnHome.json) | 初期位置に帰還する。標準では Enemy・Companion 用。帰還後は `ToyKit.AtHome` 条件か arrived 通知で遷移する。 | `ReturnHome` | Movement, Home |
| [Follow](../../ToyKit/Assets/Behaviors/Follow.lua) · [設定](../../ToyKit/Assets/Behaviors/Follow.json) | 対象を指定する。4 m 以上で歩き、10 m 以上で走る。6 m 以下で歩きに戻り、2 m 以下で止まる。 | `Idle`, `AdjustDistance`, `RunToTarget` | Movement, Target, Follow |
| [Chase](../../ToyKit/Assets/Behaviors/Chase.lua) · [設定](../../ToyKit/Assets/Behaviors/Chase.json) | 視認した対象を追い、停止距離以内か見失う距離を超えると待機する。対象と視界センサーが必要。 | `Idle`, `RunToTarget` | Movement, Target, Chase |
| [Guard](../../ToyKit/Assets/Behaviors/Guard.lua) · [設定](../../ToyKit/Assets/Behaviors/Guard.json) | 区域内で視認した相手を警戒してから追う。区域外に出ると持ち場へ戻る。対象と視界センサーが必要。 | `Idle`, `FaceTarget`, `RunToTarget`, `WalkToOffset` | Movement, Target, Guard |
| [TimedFlee](../../ToyKit/Assets/Behaviors/TimedFlee.lua) · [設定](../../ToyKit/Assets/Behaviors/TimedFlee.json) | 視認した相手から一定時間逃げて振り返る。近ければまた逃げる。対象と視界センサーが必要。 | `Idle`, `FaceTarget`, `Flee` | Movement, Target, TimedFlee |
| [AerialFollow](../../ToyKit/Assets/Behaviors/AerialFollow.lua) · [設定](../../ToyKit/Assets/Behaviors/AerialFollow.json) | 飛行可能な仲間がリーダーを追う。短い停止では滞空し、進めなければ降りて歩く。 | `Idle`, `TakeOff`, `FollowLeader`, `PlayMotion`, `Land` | Companion, Flight, Leader, Movement |
| [FollowLeader](../../ToyKit/Assets/Behaviors/FollowLeader.lua) · [設定](../../ToyKit/Assets/Behaviors/FollowLeader.json) | リーダーに追従する。Companion 専用。追従先を設定する。 | `Idle`, `FollowLeader` | Movement, Companion, Leader |

### Reaction — 対象への反応

Reaction は指定した対象との水平距離で判断する。ThreatenAndFlee は逃走開始の判断に視界センサーも使う。表の距離は既定値。

| 名前 | 動作と利用条件 | 必要な Action | タグ |
|---|---|---|---|
| [ThreatenAndFlee](../../ToyKit/Assets/Behaviors/ThreatenAndFlee.lua) · [設定](../../ToyKit/Assets/Behaviors/ThreatenAndFlee.json) | 2.3 m 以内で一度だけ威嚇して逃げる。3.5 m 以上離れると再使用できる。待機中は巡回または休憩する。 | `Idle`, `FaceTarget`, `Flee`, 単発の `PlayMotion`、任意で `Patrol` | Flee, Motion, Patrol |
| [Dialogue](../../ToyKit/Assets/Behaviors/Dialogue.lua) · [設定](../../ToyKit/Assets/Behaviors/Dialogue.json) | 会話開始時に停止して相手を向く。`playTalkMotion` が 1 なら `talk` を再生し、退出時に解除する。0 なら向きだけを整える。台詞と Push・Pop はシナリオと StateGraph が担当する。 | `Idle`, `FaceTarget`, `PlayMotion` | Target, Motion |
| [WatchTarget](../../ToyKit/Assets/Behaviors/WatchTarget.lua) · [設定](../../ToyKit/Assets/Behaviors/WatchTarget.json) | 8 m 以内で注視する。範囲を出たら最後の向きを保つ。 | `Idle`, `FaceTarget` | Target, Observation |
| [Flee](../../ToyKit/Assets/Behaviors/Flee.lua) · [設定](../../ToyKit/Assets/Behaviors/Flee.json) | 4 m 以内で背を向けて逃げ始め、10 m 以上離れると止まる。逃走開始距離を安全距離より小さくする。 | `Idle`, `Flee` | Target, Movement, Escape |
| [KeepDistance](../../ToyKit/Assets/Behaviors/KeepDistance.lua) · [設定](../../ToyKit/Assets/Behaviors/KeepDistance.json) | 3 m 未満で後退し、7 m を超えると前進する。最短距離から最長距離の範囲に入るとその場で注視する。 | `Idle`, `FaceTarget`, `AdjustDistance` | Target, Movement, Distance |

### Personality — 個性のある振る舞い

`Lazy` だけは対象がなくても動く。ほかの6種類は対象を指定して使う。視界センサーは不要。出現地点を離れた `Territorial` は対象を失うと帰還し、ほかの対象依存のプリセットは待機する。

| 名前 | 動作と利用条件 | 必要な Action | タグ |
|---|---|---|---|
| [Shy](../../ToyKit/Assets/Behaviors/Shy.lua) · [設定](../../ToyKit/Assets/Behaviors/Shy.json) | 3 m 未満で後ずさりし、7 m を超えるとついていく。移動を始めると両距離の中間の 5 m まで動く。 | `Idle`, `FaceTarget`, `AdjustDistance` | Target, Movement, Distance, Animal |
| [Curious](../../ToyKit/Assets/Behaviors/Curious.lua) · [設定](../../ToyKit/Assets/Behaviors/Curious.json) | 10 m 以内で歩み寄り、2 m 以内で観察する。相手がさらに近づいても後退しない。 | `Idle`, `FaceTarget`, `AdjustDistance` | Target, Movement, Observation, Animal |
| [Timid](../../ToyKit/Assets/Behaviors/Timid.lua) · [設定](../../ToyKit/Assets/Behaviors/Timid.json) | 6 m 以内で 0.8 秒警戒し、70% で逃走、残りは注視。10 m 離れるまで再抽選しない。 | `Flee`, `Idle`, `FaceTarget` | Target, Animal, Escape, Random |
| [Playful](../../ToyKit/Assets/Behaviors/Playful.lua) · [設定](../../ToyKit/Assets/Behaviors/Playful.json) | 2 m まで近づき、左右どちらかへ 1.5 秒回り込んでから 3 m 後ずさりする。 | `Idle`, `Strafe`, `AdjustDistance` | Target, Animal, Movement, Circle |
| [Lazy](../../ToyKit/Assets/Behaviors/Lazy.lua) · [設定](../../ToyKit/Assets/Behaviors/Lazy.json) | 8 秒休み、出現地点から半径 3 m の円周上に選んだ地点へ最長 2 秒歩く。 | `WalkToOffset`, `Idle` | Home, Idle, Random, Movement |
| [Territorial](../../ToyKit/Assets/Behaviors/Territorial.lua) · [設定](../../ToyKit/Assets/Behaviors/Territorial.json) | 出現地点の半径 10 m 以内に入った相手に 2 m まで接近。相手が外に出ると、帰還を終えるまで追跡しない。攻撃は行わない。 | `WalkToOffset`, `Idle`, `AdjustDistance`, `FaceTarget` | Target, Home, Movement, Guard |
| [Friendly](../../ToyKit/Assets/Behaviors/Friendly.lua) · [設定](../../ToyKit/Assets/Behaviors/Friendly.json) | 8 m 以内で歩み寄り、2 m 以内で自分に一度だけ `Character.Greeted` を送る。相手が 8 m より遠くに離れるか、対象がいなくなると再び挨拶できる。 | `Idle`, `AdjustDistance`, `FaceTarget` | Target, Event, Movement |

**挨拶を会話に接続する**　`Friendly` を使う State から会話用の State へ、条件 `Character.Greeted` の遷移を追加する。遷移を設定しない場合は挨拶後も相手を注視する。State に再入場すると挨拶済みの記録はリセットされる。

### Combat — 近接戦闘と詠唱

**Enemy または Companion** の戦闘用 State で使う。標的、攻撃モーション、攻撃判定を設定する。索敵、戦闘の終了、死亡、帰還先は StateGraph で決める。技の選択条件や移行例は [複数技の戦闘判断](behavior-phase3.md) と [段階変化と威嚇逃走](behavior-phase4.md) を参照。

| 名前 | 既定の動き | 必要な Action | タグ |
|---|---|---|---|
| [AggressiveMelee](../../ToyKit/Assets/Behaviors/AggressiveMelee.lua) · [設定](../../ToyKit/Assets/Behaviors/AggressiveMelee.json) | 間合いに入るとすぐに攻撃する。攻撃後の待ち時間は 0.3 秒。待機中も相手が離れれば追う。 | `Idle`, `Chase`, `Observe`, `Melee` | Melee, Chase |
| [DefensiveMelee](../../ToyKit/Assets/Behaviors/DefensiveMelee.lua) · [設定](../../ToyKit/Assets/Behaviors/DefensiveMelee.json) | 追跡せずに待ち構え、相手が 0.6 秒間続けて間合いに入っていたら攻撃する。 | `Idle`, `Observe`, `Melee` | Melee, Guard, Observation |
| [HitAndRun](../../ToyKit/Assets/Behaviors/HitAndRun.lua) · [設定](../../ToyKit/Assets/Behaviors/HitAndRun.json) | 攻撃完了後に 0.8 秒離脱、0.6 秒観察してから再接近する。攻撃が中断された場合は離脱を省く。 | `Idle`, `Retreat`, `Observe`, `Chase`, `Melee` | Melee, Chase, Escape |
| [RushAndMelee](../../ToyKit/Assets/Behaviors/RushAndMelee.lua) · [設定](../../ToyKit/Assets/Behaviors/RushAndMelee.json) | 突進設定が必要。`combo` が 1 なら突進後に通常は二連撃、低 HP 時は三連撃。0 なら突進できるときに迎撃し、それ以外は近接攻撃と追跡を選ぶ。 | `Chase`, `Melee`, `Observe`, `Rush`, `Strafe` | Melee, Rush, Chase, Health |
| [GuardAndCounter](../../ToyKit/Assets/Behaviors/GuardAndCounter.lua) · [設定](../../ToyKit/Assets/Behaviors/GuardAndCounter.json) | 対象の攻撃を防いだときに反撃する。巡回用の Guard とは別。 | `Chase`, `Observe`, `Melee`, `Retreat`, `Guard` | Melee, Guard, Counter |
| [DodgeAndCounter](../../ToyKit/Assets/Behaviors/DodgeAndCounter.lua) · [設定](../../ToyKit/Assets/Behaviors/DodgeAndCounter.json) | 回避完了後に反撃する。 | `Chase`, `Observe`, `Melee`, `Strafe`, `Dodge` | Melee, Dodge, Counter |
| [RangedAndMelee](../../ToyKit/Assets/Behaviors/RangedAndMelee.lua) · [設定](../../ToyKit/Assets/Behaviors/RangedAndMelee.json) | 投射物攻撃が必要。`shotNear` から `shotFar` までが射撃範囲。[近距離対応と射撃後の移動](behavior-phase5.md) を選べる。自動設定では `keepRange` が 1 なら後退と距離調整で射程を保ち、0 なら近接後に短く離脱する。 | `Chase`, `Melee`, `Observe`, `Retreat`, `Strafe`, `AdjustDistance`, `ProjectileAttack`, `BeginAim`, `EndAim`, `Aim`, `SeekShotPath`, `WaitForShot`, `Dodge`（任意） | Melee, Projectile, Flight, Chase |
| [AdaptiveMelee](../../ToyKit/Assets/Behaviors/AdaptiveMelee.lua) · [設定](../../ToyKit/Assets/Behaviors/AdaptiveMelee.json) | 追跡開始から攻撃間隔を計り、間合いで攻撃する。攻撃完了後は HP に応じた確率で後退・観察し、それ以外は左右に回り込む。観察後にも回り込みを抽選する。 | `Chase`, `Melee`, `Retreat`, `Observe`, `Strafe` | Melee, Chase, Circle, Health, Random |
| [PhasedMelee](../../ToyKit/Assets/Behaviors/PhasedMelee.lua) · [設定](../../ToyKit/Assets/Behaviors/PhasedMelee.json) | HP 低下で一度だけ強化し、通常技の間に距離に応じた大技を挟む。 | `Chase`, `Observe`, `Melee`、任意で `PlayMotion`, `LeapAttack` | Melee, Health, LeapAttack, Phase |
| [MultiMelee](../../ToyKit/Assets/Behaviors/MultiMelee.lua) · [設定](../../ToyKit/Assets/Behaviors/MultiMelee.json) | 至近距離では closeAttack を優先。通常技の次に finisher を確率で挟む。 | `Chase`, `Observe`, `Melee` | Melee, Chase, Random |
| [Caster](../../ToyKit/Assets/Behaviors/Caster.lua) · [設定](../../ToyKit/Assets/Behaviors/Caster.json) | cast1 は必須。最大4術を順に使う。melee を割り当てると交互・一巡後の近接も選択できる。 | `Chase`, `Observe`, `Cast`、任意で `Strafe`, `Melee` | Cast, Melee, Chase |
| [StrafeAndAttack](../../ToyKit/Assets/Behaviors/StrafeAndAttack.lua) · [設定](../../ToyKit/Assets/Behaviors/StrafeAndAttack.json) | 間合いに入ると左右どちらかに 0.8 秒回り込んで攻撃する。左右交互、拒否時反転、至近距離技を設定できる。 | `Idle`, `Chase`, `Observe`, `Strafe`, `Melee` | Melee, Chase, Circle, Random |
| [Coward](../../ToyKit/Assets/Behaviors/Coward.lua) · [設定](../../ToyKit/Assets/Behaviors/Coward.json) | 通常は攻撃後に 1 秒待つ。HP が 40% 以下なら攻撃せず、8 m まで逃げて観察する。 | `Idle`, `Flee`, `Observe`, `Chase`, `Melee` | Melee, Chase, Health, Escape |
| [Berserker](../../ToyKit/Assets/Behaviors/Berserker.lua) · [設定](../../ToyKit/Assets/Behaviors/Berserker.json) | HP が 40% 以下になると攻撃後の待ち時間を通常の 1 秒から 0.25 秒に短縮する。 | `Idle`, `Chase`, `Observe`, `Melee` | Melee, Chase, Health |

- 表は **State parameters → Auto** での初期値。`ToyKit.Battle` を選んでいる State では、同じ名前の設定は State 側の値が優先される。例えば既存の Battle を `AggressiveMelee` に差し替えても `attackCooldownSec` は引き継がれる。
- `Coward` と `Berserker` は `healthRatio` が取得できないキャラクターでは通常の攻撃間隔を使う。低 HP 時の動作には最大 HP と現在 HP を設定する。
- まず **Combat** と **Health** を選んで、同じキャラクターで逃走と猛攻を比較できる。独自の判断に変更するときは、プリセットを作品側に複製して Lua を編集する。

## 標準プリセットを追加する

[ToyKit/Assets/Behaviors](../../ToyKit/Assets/Behaviors) に同名の `.lua` と `.json` を置く。JSON の `id` は `ToyKit.Preset.<ファイル名の拡張子を除いた部分>` とする。`actionSlots` に役割ごとの `label`、`preset`、`default`、必要に応じて `required` を定義し、調整可能な項目は `defaults` と `fields` に定義する。

検索用の項目は `displayName`（表示名）、`category`（分類）、`tags`（文字列の配列）、`requirements`（利用条件）。どれも省略できる。カテゴリとタグの選択肢は各 JSON から自動的に集める。利用条件の文は説明用で、実際の利用可否はキャラクターの Role と登録済み Action に基づく。
