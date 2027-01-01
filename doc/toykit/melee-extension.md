# Melee 拡張設計案

基準は main の 592cb255。敵・仲間の `Melee` で、既存の攻撃判定区間と技ごとの踏み込みを組み合わせる。猿吉と羅刹丸の4技は要求 ID、Lua、StateGraph、当たり判定を維持する。

## 移行対象

[作品の登録処理](../../Game/OniTaiji/src/BossActions.h) と両モデルの animations、各キャラクターの combat.windows を照合した。全 ID の接頭辞は OniTaiji.。クリップ番号は各キャラクターの motions.custom にだけ設定する。

| キャラクター | ID | モーションキー | クリップ | 判定区間（正規化） | 踏み込み |
|---|---|---|---:|---|---|
| [猿吉](../../Game/OniTaiji/KitGear/Characters/Sarukichi.json) | Overhead | overhead | 5 | 0.475–0.63 | 最大 1 m、復帰なし |
| [羅刹丸](../../Game/OniTaiji/KitGear/Characters/Rasetsumaru.json) | Sweep | sweep | 3 | 0.44–0.63 | なし |
| 羅刹丸 | OverheadSmash | overheadSmash | 4 | 0.49–0.66 | なし |
| 羅刹丸 | FuryCombo | furyCombo | 6 | 0.15–0.29、0.31–0.45、0.60–0.76 | なし |

表は確認用。各段の時刻・使用する武器や拳は combat.windows だけに保持する。仲間版の猿吉にはクリップ5の判定区間がなく、Overhead は追加しない。

## 定義

Character v17 の WindowMeleeDesc に任意の型付き approach を追加する。既存の TripleThrust と SpinSweep は省略のまま。Player の SkillDesc、標準 ToyKit.Melee の State 設定、Rush、Cast は変更しない。

```json
{
  "id": "OniTaiji.Overhead",
  "preset": "Melee",
  "settings": {
    "timingSource": "HitWindows",
    "motion": "overhead",
    "approach": {
      "stopDistance": 1.25,
      "maxDistance": 1.0,
      "returnRatio": 0.0
    }
  }
}
```

| 設定 | 対応する AttackTiming | 検証 |
|---|---|---|
| stopDistance | attackRange | 0 以上。停止間合いの上限（m） |
| maxDistance | maxApproach | 0 より大きい最大前進距離（m） |
| returnRatio | returnRatio | 実際に進んだ距離に対する復帰率。0〜1 |

指定時は3項目とも必須。有限数のみ許可し、未知キー、型違い、解決できないモーション、判定区間のないクリップを拒否する。省略時は従来どおり最大前進距離 0。既存の v17 データに既定値を書き足さない。ToyKit が読み書きと検証を担当し、Designer は型付き設定を編集する。

## 開始から終了まで

1. [MakeWindowMeleeAction](../../ToyKit/src/KitCharacter/Actions/MeleeAction.cpp) の開始条件を維持する。有効で生存中の対象と BodyCollider が必要。水平距離が State の combat.attackRange 以下のときだけ開始する。踏み込み分を射程に加算しない。
2. 先頭の判定区間と approach を AttackTiming に渡す。AttackSpec は useContextTarget=true、useStateApproach=false。Movement と UpperBody、優先度 1、割り込み不可、被弾中断を維持する。
3. [CharacterCombat](../../ToyKit/src/KitCharacter/Combat/CharacterCombat.cpp) が開始時に方向と距離を決める。停止間合いは min(MeleeReach, stopDistance)、前進量は clamp(水平距離 − 停止間合い, 0, maxDistance)。停止間合いが 1.25 m で対象まで 2 m なら 0.75 m 前進する。壁、復帰、各段の発生・終了処理は既存経路を使う。
4. [TargetedAttack](../../ToyKit/include/KitCharacter/Actions/MeleeAction.h) が対象消失と終了処理を担当する。攻撃後の技選択や待ち時間は引き続き Behavior が決める。4技に固有の追尾・旋回・予告処理はないため、初版では追加しない。

## Designer と登録

- Character Designer の Actions で Melee の HitWindows を選んだ行に「踏み込み」を追加する。オンのときだけ距離・復帰率を表示し、オフで approach を省略する。攻撃開始距離は State 側の設定であることを明記する。複製・保存・再読込・単体試行を確認する。
- 4技は対応する個体の actionDefinitions に移し、BossActions.h の4件の登録と Overhead 専用分岐を削除する。Roar、LeapSmash、仲間の Strafe 補正は残す。モデル名検索は残る2技で引き続き必要。
- CharacterAPI.json の作品固有登録から4件を除き、BehaviorAPI.lua には各 ID を1回ずつ残す。現在の MakeWindowMeleeAction では説明が汎用文になるため、従来の補完文を維持するには任意の description を WindowMeleeDesc に追加し、未指定時は従来の生成文を使う。説明を ID 別に C++ へ埋め込まない。

## 実装順と影響範囲

1. 移行前の4技を 20 / 60 Hz で測定する。開始距離の内外と境界、クリップ、各段の判定、命中数、最大移動量、終了位置、被弾・死亡・対象消失時の後始末を記録する。
2. ToyKit の型、保存・検証、AttackTiming への変換を追加する。省略、復帰率 0・0.5・1、近距離、壁際、不正値のテストを行う。
3. Designer の編集・複製・試行と補完説明を追加する。Player の通常攻撃、敵と仲間の既存 Melee を回帰確認する。
4. 2体の定義と4件の旧登録を同時に切り替えて API を再生成する。[GameplaySmoke](../../tests/Smoke/GameplaySmoke.cpp) の Player にも Sweep 等が登録されるという前提を、羅刹丸だけに登録される検証へ置き換える。[CharacterWorkflow](../../tests/Smoke/CharacterWorkflow.cpp) ではクリップ6も実際の要求 ID から検証する。従来の試験と移行前の測定を再実行する。

影響は中程度。共通の移動・衝突計算や ToyLib の変更は想定しない。意図的な変更は4技の登録範囲が作品全体から所有キャラクターに絞られる点。Roar は判定なし、LeapSmash は独自の開始距離と対象予告を持つため別途設計する。
