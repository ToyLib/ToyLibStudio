# PlayMotion 拡張と羅刹丸の咆哮

main の eb9dcc1e を基準とする設計案。Character Designer でモーションを技に固定し、Behavior から ID だけで呼べるようにする。最初の移行対象は OniTaiji.Roar。

## 呼び出しとデータ

Character v17 の actionDefinitions に次の定義を追加し、羅刹丸の motions.custom に roar = 5 を登録する。クリップ番号はモデル上の Roar と照合する。

```json
{
  "id": "OniTaiji.Roar",
  "preset": "PlayMotion",
  "settings": {
    "description": "羅刹丸が咆哮する",
    "motion": "roar",
    "mode": "TargetedAttack"
  }
}
```

| 定義 | 要求引数 | 実行 |
| --- | --- | --- |
| 標準 ToyKit.PlayMotion と settings が空の別名 | Motion | 従来通り name、blendIn、blendOut、loop を要求時に指定 |
| 固定 Normal | なし | 定義したキーを通常再生。会話や待機演出に使う |
| 固定 TargetedAttack | なし | 対象を必要とし、攻撃中の状態で一度だけ再生。接触判定なし |

- ToyKit の ActionBindingDesc に固定用 PlayMotionDesc を追加する。空設定は既存の PresetActionDesc として保持する。固定定義は motion と mode を必須にし、説明は任意。要求時の上書きは受け付けない。
- Normal は全ロールで既存 PlayMotionAction を共有する。blendIn は 0.1 秒、blendOut は 0 秒、loop は false が既定。ブレンドは有限の非負値に限る。ループは明示停止まで継続し、中断時に後続動作を上書きしない。
- キーは ResolveMotionClips で Player の上書きも含めて解決する。定義側が文字列を所有し、一時的な MotionRequest の参照を保存しない。
- TargetedAttack は初版では combat を持つ Enemy・Companion 用。loop、ブレンド指定、攻撃判定や踏み込みの設定は許可しない。未登録キー、未知の mode、部分的な設定は検証エラーにする。
- CharacterFile、検証、RegisterActions、CharacterRegistry の登録経路を揃える。固定定義は ActionSource::Character、ActionArgument::None とし、装備したキャラクターだけに公開する。

## 咆哮の挙動を保つ条件

[現行の登録処理](../../Game/OniTaiji/src/BossActions.h) と同じ TargetedAttack と AttackSpec を使う。通常再生に無敵処理や効果音のタイマーを追加すると、攻撃状態と発火時刻がずれる。

- Movement と UpperBody を占有し、優先度 1、割り込み不可、再開なし、被ダメージ時キャンセルを維持する。
- 開始には有効で生存中の対象と BodyCollider が必要。距離や視線の制限は設けない。開始時に対象を向き、追尾も踏み込みもしない。対象の消失・無効化・死亡、自身の死亡で中断する。
- AttackTiming は正規化区間 0〜1、useHitbox は false。初回の攻撃更新で OnAttackActive を一度発火する。接触ダメージは出さない。無敵は既存の IsAttacking と invulnerableDuringAttack に従う。終了・中断時の解除も AttackAction に任せる。
- [戦闘 Lua](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Rasetsumaru_Battle.lua) の ctx:request("OniTaiji.Roar") を維持する。低 HP で一度だけ要求が成立し、Started で激昂、以後の待ち時間を 0.75 倍にする判断は Lua に残す。

## 移行範囲と実装順

1. 現行の咆哮をテストで固定する。ToyKit に型、読み書き、検証、固定 Normal の実行を追加し、動的要求と空設定の別名も回帰確認する。
2. TargetedAttack の登録と実行を追加する。ToyKitGear の SkillPanel で要求時指定と固定を切り替え、固定時はモーション一覧とモード別の設定を表示する。RuntimePreview と Action Lab で引数なしの試行と停止を確認する。停止中の Enemy でも CancelAction で解除する。
3. 羅刹丸のデータ移行と同時に専用のネイティブ登録とバインダーを削除する。跳躍警告と猿吉の移動補正を残す。GameApp の羅刹丸の音判定は roar キーを使う。ShadowOni と厄災の共有分岐は既存のクリップ判定と特殊音を照合し、必要なキーを移してから未使用の FindCombatMotion を削除する。
4. CharacterAPI と BehaviorAPI を再生成し、専用登録の消滅とキャラクター由来の ID・説明を確認する。羅刹丸の定義数の期待値を 4 から 5 に更新し、プリセット一覧と使用例を更新する。

## 受け入れ確認

- 保存・再読込で空設定、固定 Normal のループとブレンド、固定 TargetedAttack のキーと説明を保持する。無効設定の拒否と他キャラクターからの要求拒否を確認する。
- GameplaySmoke で既存の会話、浮遊ループ、単発再生、キャンセルを確認する。対象なし、遠距離、対象移動、死亡・消失、自然終了で向き、占有、攻撃状態、無敵解除、発火回数、無ダメージを確認する。
- CharacterWorkflow の攻撃順 3 → 4 → 5 → 6 → 3 → 8、咆哮後 61〜67、連撃後 109〜115 の既存フレーム範囲と次の跳躍警告を維持する。20 Hz と 60 Hz の移行前後を同じ条件で比較する。
- 関連ビルドと CTest、OniTaijiEventSmoke の --boss を実行し、実機で咆哮音が一度だけ鳴ること、通常打撃音と厄災の特殊音を確認する。
