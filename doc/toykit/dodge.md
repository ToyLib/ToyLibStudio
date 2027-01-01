# Dodge プリセット

基準は main の 27c344d4。最初の確認対象は桃太郎のロックオン中の横回避と、Orc が相手を向いたまま行う後退回避。回避するタイミングと方向を Behavior が決め、Action が移動量、被弾、硬直、再使用待ちを管理する。

## 1. 呼び出しと設定

MoveTo と同じく、Player・NPC・Enemy・Companion に `ToyKit.Dodge` を標準登録する。標準 Behavior では actionSlots の dodge に割り当て、独自 Behavior から直接呼ぶ場合は requiredActions に ID を宣言する。既存のグラフ、入力、敵の判断は変更しない。

```lua
-- 桃太郎の右ステップ。入力の立ち上がりで一度だけ要求する
local result, handle = ctx:request("ToyKit.Dodge", {x=1, z=0})
```

```lua
-- 敵の後退。下記の個体設定を使用する
local result, handle = ctx:request("Game.Backstep", {x=0, z=-1})
```

x は右、z は前を正とするローカル方向。両方とも必須の有限数。ゼロベクトルは Rejected。斜めは正規化し、入力の強さで移動距離が変わらないようにする。Player は有効なロック対象、AI は要求時の有効な対象への水平ベクトルを前とし、対象不在・同位置なら体の正面を使う。右は Strafe の正方向に合わせる。開始時に軸を固定し、途中の対象移動・消失で軌道を曲げない。移動方向へ体を回さず、既存のロックは維持する。

### Character Designer の設定

方向は要求ごとに渡す。距離や無敵時間はキャラクターの技として調整する。初期値は調整用の既定値。

| settings | 既定値 | 意味 |
|---|---:|---|
| distance | 2.0 | 水平移動距離。正数 |
| duration | 0.25 | 移動する秒数。正数 |
| recovery | 0.10 | 移動後に操作を拘束する秒数。0 以上 |
| cooldown | 0.60 | 終了後から次の回避までの秒数。0 以上 |
| motion | 省略 | MotionTable のキー。指定時は解決必須 |
| invulnerable | 省略 | 有効にする場合のみ秒単位の start / end を指定 |

```json
{
  "id": "Game.Backstep",
  "preset": "Dodge",
  "settings": {
    "distance": 1.5,
    "duration": 0.25,
    "recovery": 0.15,
    "cooldown": 0.8,
    "motion": "retreat"
  }
}
```

Character v17 の actionDefinitions に型付きの DodgeDesc を追加する。自動割り当ては保存不要。標準 ID の明示設定は自動割り当てを置き換え、別 ID は独立した設定を持つ。空の settings は既定値に解決する。数値は有限、未知キーや不正な区間は拒否する。読み書き・検証は ToyKit が担当する。既存 40 件の書き換えは不要。旧ビルドでは新しい Dodge 設定を含む定義を利用できない。

## 2. 実行規則

1. **開始**　[ActionController](../../ToyKit/src/KitCharacter/Actions/ActionController.cpp) の通常の検査に加え、接地、支持面、胴体、方向、再使用待ちを確認する。移動不能、空中、攻撃中、他の単発モーション中は拒否する。最初の足元が安全でなければ Rejected。拒否時は移動・無敵・再使用待ちを開始せず、既存の Action も中断しない。
2. **移動**　初版は等速。経過時間を duration で打ち切った累積予定距離の差分だけ進む。大きな dt は短い区間に分け、[GroundPath::Trace](../../ToyKit/src/KitCharacter/Actions/Navigation/GroundPath.h) で壁・崖・段差を確認する。最後の安全位置で止め、壁沿いの滑走や迂回はしない。[Character](../../ToyKit/src/KitCharacter/Character.cpp) の非公開 MoveUntilWall を内部で使う向き変更なしの移動 API を追加し、実際の変位も確認する。WalkToward は移動先へ向き直るので使用しない。
3. **硬直**　移動完了後も recovery の間はチャンネルを保持する。途中で遮断されたらその場で移動と無敵を終了し、硬直を経て Failed / blocked。移動から硬直へまたがる dt は余りだけを硬直に使う。ヒットストップ中は進行を止める。
4. **終了**　正常終了は Completed / dodged。被弾・死亡・ステート退出・明示取消は既存の Cancelled と理由を使う。Finish で保護と移動制御を必ず解除する。割り込み先、死亡、被弾のアニメーションは上書きしない。開始済みなら失敗・取消でも再使用待ちを適用する。

**競合**　Movement と UpperBody を占有し、優先度 1、割り込み不可、被弾中断あり、Pop 復帰なし。優先度 0 の MoveTo は中断できる。Melee や Rush からのキャンセル回避は認めない。既存の入力速度が重ならないよう、Player では成功時に通常移動の残留入力を消す。通常移動を実行する前に回避を要求し、成功時は同フレームの通常入力を送らない。既存の桃太郎のボタン割り当ては別途決める。

**再使用待ち**　[Rush](../../ToyKit/src/KitCharacter/Actions/Movement/RushAction.cpp) の個体別バインドを参考に、同一個体の全 Dodge ID で Cooldown を 1 個共有する。別名の交互使用で待ち時間を回避できないようにする。待ち時間は実行した設定を使用し、終了フレームの dt を二重に消費しない。別キャラクター・別プレビューとは共有しない。開始拒否中の連打を避ける判断は Behavior 側に置く。

## 3. 被弾とモーション

- 無敵は既定でなし。有効化例は `"invulnerable": {"start": 0.03, "end": 0.15}`。開始からの秒数で `0 <= start < end <= duration`。開始を含み終了を含まない。開始が 0 なら TryStart 成功時から有効。判定は被弾処理時の Action 経過時間を使う。
- Character::DispatchHit の OnAttackReceived 通知より前で、既存の攻撃中無敵と回避中の保護をそれぞれ確認する。回避専用の保護は所有者付きで解除し、攻撃無敵や発光設定を書き換えない。保護中は対象の攻撃による HP 減少・ノックバック・被弾通知を発生させない。コライダーは有効に保つ。DispatchHit を経由しない直接の HP 操作は対象外。
- 桃太郎と Orc のモデルには回避専用名のクリップがない。motion 省略時は Player のロック時に lockOnMove、通常時に run、Enemy・Companion の後退に retreat、横に strafe、前進に chase、NPC に wander を使う。桃太郎の 19 番は歩行なので仮の見た目になる。専用クリップは後から custom キーで指定できる。移動の長さと終了時刻は Action が管理し、クリップの長さには依存しない。
- 自分のモーションだけを終了し、Player のロック中は battleIdle、ほかは idle に復帰する。ロックの有無は終了時に再評価する。

## 4. 影響と実装順

| 段階 | 対象 | 完了条件 |
|---|---|---|
| 1 | ToyKit の CharacterDesc、CharacterFile、検証、ActionRequest、Lua 引数 | DodgeDesc と方向専用の DodgeRequest を追加。ActionArgument は末尾追加。既定値・別名・無敵区間の保存と再読込、不正値の拒否 |
| 2 | ToyKit の Action、Character、登録と個体別の再使用待ち | 接地、方向、移動、硬直、中断、無敵解除を実装。既存の攻撃無敵と MoveTo を回帰確認 |
| 3 | ToyKitGear と生成 API | Actions で距離・秒数・モーション・任意の無敵区間を編集。単体試行と Action Lab で方向を選び、予定線、実移動、状態、終了理由を表示。Lua 補完と 3 作品の API を更新 |
| 4 | GameplaySmoke、Designer・保存テスト | テスト用の桃太郎と Orc で比較。ゲームの既存設定・Lua は変更せず、オンデマンドの利用に限定 |

主なリスクは被弾処理と Player の移動入力。ToyLib の物理、既存の敵 AI、操作マッピング、既存 StateGraph の変更は予定しない。

### 回帰確認

- 20 Hz と 60 Hz で前後左右・斜めの距離、時間、向き、硬直を比較。途中で対象が移動・消失しても同じ軌道になること。
- 壁際の開始拒否、途中の壁・崖・足場消失、通過可能な段差、大きな dt、空中拒否を確認する。
- 無敵なし、開始前、開始境界、終了境界、硬直中、被弾・死亡・明示キャンセル直後を比較する。攻撃中無敵を使う猿吉への影響も確認する。
- MoveTo からの割り込み、攻撃中の拒否、別名での再使用、2 個体の独立、ステート退出、Player の手動操作復帰を検証する。


## 5. 実装メモ

- [DodgeAction](../../ToyKit/src/KitCharacter/Actions/Combat/DodgeAction.cpp) は 1 回の移動を最大 0.1 ごとに分割し、各区間の開始時に支持面と体幅を確認する。最初の区間を進めない場合は拒否する。斜めで横成分の方が大きければ横移動のクリップを使う。
- 回避中の入力制御と被弾保護は Character が所有する。通常移動やロックオン移動の速度を消し、AI の旋回を止める。回避のインスタンスを照合して解除する。既存の攻撃中無敵・発光設定はそのまま使用する。
- 再使用待ちは Character に保持し、ActionController の更新冒頭で進める。Finish で待ち時間を設定した更新では減算しない。ヒットストップ中は待ち時間も停止する。
- [Designer の操作](designers/character.md) と [OpenGL の回帰テスト](../../tests/Smoke/GameplaySmoke.cpp) を参照。ゲーム内のボタン、Lua、StateGraph、キャラクター定義は変更しない。

[DodgeAndCounter](behavior-phase5.md) は進路が塞がれた場合に限り、別方向を一度試せる。要求の `fallbackSide` は左右の -1 または 1 を指定する。省略時は再試行しない。
