# LeapAttack プリセット設計

基準は main の 6fef56a7。初版は Enemy・Companion の「対象を予告して、開始時の方向へ跳び込み、指定モーションの攻撃判定で打つ」技を扱う。最初の移行対象は羅刹丸の OniTaiji.LeapSmash。通常の Melee とは独立した開始距離と、対象に対する予告の開始・解除を持つ。

## 現行の挙動を基準にする

- [戦闘 Lua](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Rasetsumaru_Battle.lua) は咆哮後、大技の順番で通常間合いより遠く、水平距離が 7 m 以下なら跳び込みを選ぶ。近距離では三連撃、7 m を超えると追跡する。大技後の追加待ち 0.8 秒も Lua が管理する。
- [跳び込み攻撃の開始判定](../../ToyKit/src/KitCharacter/Actions/MeleeAction.cpp) は有効な対象と BodyCollider を必要とし、7 m ちょうどまで受け付ける。近距離を除外する判断は Lua 側だけにある。
- [羅刹丸の定義](../../Game/OniTaiji/KitGear/Characters/Rasetsumaru.json) はクリップ 8 の 48〜65% で club・fistL・fistR を有効化する。跳躍の見た目はモーションに任せ、キャラクターの移動は既存の水平踏み込みを使う。攻撃の向きと移動先は開始時に決まり、対象が動いても追尾しない。
- [鬼ヶ島の HUD](../../Game/OniTaiji/src/Field/OnigashimaScene.cpp) は対象の OniTaiji.LeapTarget を見て名前入りの警告を出す。現行に地面の予告円や着地時の追加ダメージはない。

## 定義

Character v17 の actionDefinitions に型付き LeapAttackDesc を追加する。設定必須のため自動登録はせず、Behavior は従来の ID を一度要求してハンドルで終了を待つ。motions.custom に leapSmash = 8 を追加する。

```json
{
  "id": "OniTaiji.LeapSmash",
  "preset": "LeapAttack",
  "settings": {
    "description": "羅刹丸が跳び込んで金棒を叩きつける",
    "motion": "leapSmash",
    "startRange": 7.0,
    "approach": {
      "stopDistance": 4.0,
      "maxDistance": 3.0,
      "returnRatio": 0.0
    }
  }
}
```

- startRange は開始可能な水平距離。正の有限値。攻撃判定の半径には使わない。羅刹丸の Lua にも選択上限 7 があるため、将来値を変える際は両者の整合を確認する。初版では既存の Lua を維持する。
- approach は [MeleeApproach](melee-extension.md) を必須で再利用する。復帰率の既定は 0。実際の停止間合いは min(MeleeReach, stopDistance)。十分なリーチがあれば 6 m 先には 2 m、7 m 先には 3 m 前進する。壁で短縮される。
- motion は解決可能で、同じクリップに combat.windows が必要。時刻や部位はそこだけに定義する。description は省略可能。ToyKit で型、未知キー、範囲、ロール、重複 ID を検証する。従来の Melee の省略時動作と保存形式を維持する。

## 実行と予告

1. [MakeWindowMeleeAction](../../ToyKit/src/KitCharacter/Actions/MeleeAction.cpp) から、クリップ解決、先頭区間と踏み込みの AttackSpec 変換を共通化する。通常の Melee は State の間合い、LeapAttack は startRange を使う。Movement と UpperBody を占有し、優先度 1、割り込み不可、Pop 復帰なし、通常の被弾中断を維持する。
2. [TargetedAttack](../../ToyKit/include/KitCharacter/Actions/MeleeAction.h) を再利用し、TryStart が成功したときだけ OnTargetChanged(true) で予告する。対象は TargetHandle で保持する。拒否時の通知はゼロ。新たな接地・射線条件は加えない。
3. ToyKit の CharacterRegistry に任意の予告コールバック onLeapWarning を設け、開始・解除時に要求 ID、対象ハンドル、開始か解除かを渡す。[鬼退治の登録処理](../../Game/OniTaiji/src/BossActions.h) は該当 ID に限り OniTaiji.LeapTarget を更新する。作品固有のキー・文言・音は ToyKit に持ち込まない。コールバックなしでも実行可能とする。複数の術者が同一対象を狙う場合は Game 側で対象ごとの予告数を管理し、最後の解除まで表示を維持する。
4. [CharacterCombat](../../ToyKit/src/KitCharacter/Combat/CharacterCombat.cpp) の移動・壁停止・全判定区間を使用する。判定開始に向けて前進し、モーション完了で終了する。対象移動では継続、対象消失・撃破では従来どおり中断する。
5. 完了、手動解除、対象消失、被弾、死亡、ステート退出で Finish に集約し、開始済みの予告だけを一度解除する。消失した対象への書き込みを避ける。攻撃判定と操作復帰は既存の AttackAction に委ねる。予告は判定開始後も技の終了まで維持する。

## Designer と移行

- Actions に LeapAttack を追加。HitWindows のあるモーション、開始距離、踏み込み、説明を編集する。Melee の入力欄を共用する。単体試行で対象を動かし、開始時の方向、予定移動先、実際の移動量を比較できるようにする。予定移動先は壁による短縮前の参考値と明記する。
- 羅刹丸だけに同じ ID で登録する。BossActions.h の LeapSmash 登録、専用の BossAttack、クリップ名検索と踏み込み分岐を削除する。Roar は判定なしの既存処理を保持し、仲間版猿吉の Strafe 補正は維持する。
- CharacterAPI.json の作品固有登録から1件を削除し、BehaviorAPI.lua の ID・説明は保持する。既存の StateGraph、Lua、HUD、モデル、攻撃判定区間は変更しない。

## 実装順と検証

1. 移行前の [CharacterWorkflow](../../tests/Smoke/CharacterWorkflow.cpp) を基準に、20 / 60 Hz で距離 6、7、7 超、通常間合い内の直接要求、対象の横移動、壁際を記録する。技順 3 → 4 → 5 → 6 → 3 → 8 と大技後の待ちを確認する。
2. 型・保存・検証と共通の攻撃設定を実装する。保存再読込、不正値、未解決キー、判定なし、Melee の既存4技を回帰確認する。
3. 予告と Designer を追加する。拒否、自然終了、被弾、死亡、対象消失、同時予告、再要求で通知回数と残留を確認する。複製した別 ID も試す。
4. 羅刹丸を移行し旧登録を削除する。生成 API、GameplaySmoke、character_workflow、OniTaijiEventSmoke の --boss で判定、予告解除、対象再選択、咆哮を確認する。

影響は中程度。注意点は予告の解除漏れと Melee の共通化による開始条件の混同。ToyLib の物理変更は不要。障害物を飛び越す軌道、高度・滞空時間の制御、着地範囲攻撃、地面の予告表示は別途、衝突・着地失敗時の仕様を決めてから追加する。

## 回帰テスト

- [CharacterTests](../../tests/ToyKit/CharacterTests.cpp) で保存・再読込と、無効な射程・最大距離・判定区間のないモーションの拒否を確認する。
- [GameplaySmoke](../../tests/Smoke/GameplaySmoke.cpp) の CheckBossMelee は移行前後とも水平距離 3、6、7 m での開始と 7.01 m での拒否を比較する。開始後に対象を横へ動かし、進行方向、壁際の停止、攻撃判定回数、完了時の予告解除を確認する。
- CheckLeapWarnings は二体による同時予告、手動解除、退出、被弾・死亡通知を検証する。CheckLeapPreview は複製した別 ID の単体試行と元の技の Action Lab 試行で予定位置の固定と中断を確認する。鬼退治の名前入り予告を出す ID は OniTaiji.LeapSmash のみ。
