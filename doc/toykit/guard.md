# Guard プリセット設計

基準は main の 55d4c8cf。桃太郎が正面の攻撃をボタン長押しで防ぎ、敵が予備動作に合わせて短時間だけ構える場面を同じ Action で扱う。初版は地上で足を止める防御。パリィ、反撃、スタミナ、ガード崩し、移動しながらの防御は対象外。

## 1. Behavior と Action の役割

既存の [ToyKit.Preset.Guard](../../ToyKit/src/KitCharacter/Behavior/PresetBehaviors.cpp) は持ち場の警備を担当する Behavior。名前・挙動を維持する。新しい Action は標準 ID を `ToyKit.Guard`、プリセット名を `Guard`、Designer の説明を「正面の攻撃を防ぐ」とする。既存の警備 AI に自動で防御させない。

Player・NPC・Enemy・Companion で共用する。Behavior の requiredActions に使用する ID を宣言し、構え始めに一度だけ要求する。保持中の毎フレームの再要求は不要。

```lua
-- Player の押下時。成功した場合だけハンドルを保持する
local result, handle = ctx:request("ToyKit.Guard")
if result == "Started" then
    self.guard = handle
end

-- ボタンを離したとき
if self.guard then
    ctx:cancel(self.guard)
    self.guard = nil
end
```

```lua
-- AI は構え開始から 0.8 秒で自動解除
local result, handle = ctx:request("Game.Shield", {duration=0.8})
```

押下と解除は別々の入力処理。保持中は ctx:status で終了を検出してハンドルを破棄し、入力を離すまで再発動しない。入力を失う UI や会話へ移る際は明示解除またはステート退出で解除する。桃太郎の既存ボタン割り当ては変更しない。

## 2. 調整項目

Character v17 の actionDefinitions に型付き GuardDesc を追加する。自動登録は保存不要。標準 ID の上書きと別 ID での登録は Dodge と同じ方式にする。パラメーターは仮値。

| settings | 既定値 | 意味 |
|---|---:|---|
| angleDeg | 120 | 防御する水平角の全幅。正面から左右各 60 度。0 より大きく 360 以下 |
| reduction | 0.75 | 防御力適用前の攻撃値を減らす割合。0 より大きく 1 以下 |
| startup | 0.10 | 構え始めから防御有効までの秒数。0 以上 |
| motion | 省略 | 構えを維持するモーションキー。明示した場合は解決必須 |

```json
{
  "id": "Game.Shield",
  "preset": "Guard",
  "settings": {"angleDeg": 120, "reduction": 0.75, "startup": 0.1, "motion": "guard"}
}
```

数値は有限値に限る。時間指定は要求時の GuardRequest.duration だけに持たせ、省略時は手動解除まで維持する。指定時は startup を超える正数とする。未知キーと型違いは Lua 引数エラー、範囲違反は Rejected。引数種別は ActionArgument の末尾に追加し、別 ID でも同じ検証を使う。

桃太郎のモデルの 1 番は `Armature_RPG|guard`。まずテスト用コピーの motions.custom.guard に割り当て、ループの継ぎ目と構えの姿勢を確認する。番号は ToyKit に埋め込まない。motion 省略時は custom の guard を優先し、未設定なら Player は battleIdle、ほかは idle で代用する。初版では既存データの一括移行や標準モーションキーの追加は不要。

## 3. 構え・維持・解除

- **開始**　接地、移動可能、攻撃・単発再生・回避中でないことを確認する。Movement と UpperBody を占有し、優先度 1、割り込み不可、Pop 復帰なし。MoveTo は中断可能。Melee、Rush、Dodge との同時実行は拒否する。Guard から回避へ移るときは Behavior が先に解除する。
- **構え**　移動入力と旋回の残りを止める。ロック対象または AI の対象が有効なら開始時にその方向を向き、以後は向きを固定する。対象を失っても解除しない。経過時間が startup 未満なら通常被弾。startup が 0 の場合は開始成功時から有効。ヒットストップ中は時間を進めない。
- **維持**　防御に成功してもハンドルは Running のまま。連撃は既存の命中ごとに角度を再判定する。時間指定があれば開始から duration に達した更新で Completed / expired。足場を失ったら Failed / airborne。
- **解除**　手動解除は既存の ctx:cancel を使い Cancelled / Requested。退出・被弾・死亡は既存の理由を維持する。初版は解除後の硬直なし。Finish は自分の防御状態だけを解除し、通常操作を復帰させる。死亡・被弾・次の技のモーションを上書きしない。

[ActionController](../../ToyKit/src/KitCharacter/Actions/ActionController.cpp) の Finish の戻り値は次の要求 ID に使う。防御成功の通知には使わない。現在の状態と直近の防御成否は InspectGuard で Designer に公開する。

## 4. 被弾判定と通知

[Character::DispatchHit](../../ToyKit/src/KitCharacter/Character.cpp) を判定箇所にする。既存の攻撃無敵・Dodge 無敵を先に処理し、無敵で無効になった攻撃を防御成功として数えない。通常時は従来の経路を維持する。

1. 正の damage と有効な水平方向のある接触を対象にする。hitDirection は攻撃側から被弾側への向きなので、逆向きと防御者の水平正面を正規化して内積を取る。内積が cos(angleDeg / 2) 以上なら成功。境界は含む。方向不明の直接 ReceiveHit は防御対象外。飛翔体は命中時の接触方向を使い、発射主の現在位置は参照しない。
2. 部位倍率適用後の damage を D とし、軽減後は reduction が 1 なら 0、それ以外は max(1, round(D × (1 − reduction))) とする。攻撃元のパラメーターは変更せず、被弾側のコピーに反映する。[標準 HP 処理](../../ToyKit/include/KitCharacter/Combat/Health.h) はその後に防御力と最低 HP を適用する。例として D が 20、防御力が 2、軽減率が 75% なら HP 減少は 3。装備などで最終 HP の軽減割合は変わる。
3. 成功時はノックバックを抑止する。OnAttackReceived は軽減後の値で 1 回通知し、呪印などの追加効果は維持する。完全防御でも接触は消さない。HP が減ったときだけ従来どおり OnDamaged と対応する攻撃側の命中通知を発行する。完全防御で HP が減らないときのガード音・火花は専用 OnGuarded 通知を使う。入力値、軽減後の値、方向を渡し、最終 HP 減少量との混同を避ける。
4. **部分軽減でも構えを維持する。** 現状は [CharacterRuntime](../../ToyKit/src/KitCharacter/CharacterRuntime.cpp) が HP 減少時に controller.Damaged を呼ぶ。DamageEvent 末尾に既定 false の guarded を追加し、致死時は常に Death、非致死の防御成功時だけ当該 Guard の被弾中断を除外する。ほかの Action の cancelOnDamage と通常の被弾イベントは維持する。背面・構え中など通常被弾で HP が減れば Guard も中断する。通知中に別の被弾や解除が起きても後続の攻撃に成功フラグを持ち越さない。
5. 作品固有の HP 処理が damage を使わない場合や、HP を直接変更する処理には汎用の軽減率を保証できない。鬼退治では [呪印](../../Game/OniTaiji/src/Field/OnigashimaScene.cpp) と、被弾通知で動く行動遷移・演出を個別に確認する。Behavior が遷移を選んだ場合はステート退出を優先する。

## 5. 実装順と影響

| 段階 | 対象 | 確認項目 |
|---|---|---|
| 1 | ToyKit の定義、保存、要求、Lua | GuardDesc と GuardRequest、同名の警備 Behavior との共存、別名、保存・再読込、無効値 |
| 2 | Character、Action、被弾イベント | 方向、構え時間、軽減、完全防御、致死、中断と入力復帰。Dodge の入力停止処理を共通化する場合は既存の挙動を再検証 |
| 3 | Designer、補完、生成 API | 設定欄、単体試行、Action Lab の開始・解除・正背面の模擬攻撃。防御扇形、構え中／有効、軽減前後の値を表示。3 作品の API を更新 |
| 4 | 保存・実行テスト | 桃太郎と Orc のテスト用コピーで確認。既存の操作・AI・キャラクター定義を変更しない |

影響が最も大きいのは被弾通知と中断条件。ToyLib の物理変更は想定しない。既存 40 件の定義と StateGraph は維持する。新しい設定を含むファイルは Guard 対応ビルドで使用する。

### 回帰テスト

- 20 / 60 Hz で開始直後、有効区間の境界、時間切れ、手動解除、再要求、死亡、会話への遷移、対象消失を確認する。
- 正面・角度境界・側面・背面、近接・飛翔体・方向不明、連撃、部位倍率、防御力、最低 HP、完全防御、呪印付き攻撃を比較する。模擬攻撃は方向を持つ実際の接触経路を使う。
- 防御成功時の HP 減少、通知回数、ノックバック、致死判定を確認する。未使用時は既存のダメージ、攻撃無敵、Dodge、MoveTo、警備 AI の結果と照合する。
- 2 個体で防御状態が独立すること、標準 ID と別 ID が重複起動しないこと、解除後に通常の移動・攻撃・回避ができることを確認する。

## 実装後の確認範囲

[GameplaySmoke](../../tests/Smoke/GameplaySmoke.cpp) の CheckGuard は Orc のテスト用定義で 20 / 60 Hz の有効化と満了、Lua 引数、MoveTo の中断、Dodge と Melee の競合、手動解除を確認する。CheckGuardPreview は桃太郎のコピーでクリップ 1 の選択、正面・角度境界の連撃、背面、構え中、方向不明、完全防御、軽減後の死亡を確認する。通常被弾後はノックバックが終わるまで再開できない。

既存の入力や AI からの自動発動は追加していない。実機での構えの見栄えとループの継ぎ目、作品固有の呪印付き飛翔体との組み合わせは目視確認の対象として残す。

[GuardAndCounter](behavior-phase5.md) は正常終了後に `ctx:guardSucceeded(handle)` で防御結果を確認する。別の敵からの攻撃だけを防いだ場合は反撃しない。
