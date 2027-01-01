# Phase 2　平常行動と帰還通知

標準プリセットは同じスロットと設定を C++ と Lua で使う。既存の State 名、遷移、実装言語、抽選と判定の順序を維持する。作品固有の名前は作品データに置く。

1. PatrolOrWatch は入場時だけ待機し、経路を優先する。経路がなければ視認時のみ振り向く。Grandfather、Grandmother、Master の Roam を置換する。
2. WanderAndFlee は Bunny の徘徊、警戒、逃走、観察、帰還を一つの State で実行する。ToyKit.Flee の設定を共有し、停止範囲内では徘徊時間を進めない。被弾遷移はグラフに残す。
3. IdleVariation は固定 PlayMotion を最大4枠で選ぶ。待機時間、開始順、反復を調整できる。実行時引数の形式をスロット検証と Designer の候補に反映する。Noriko は休憩 Utility を共有し、威嚇、逃走、巡回を作品側で制御する。再生中断と抽選順を維持する。
4. ReturnHome に任意の arrived スロットを追加する。State の signalBindings で登録済み Self イベントを選ぶ。未設定なら通知しない。Cactoro と GroveSpirit は帰還要求後、距離0.1以下で毎更新 Cactoro.Arrived を発行する。発行回数や遷移優先度を変えない。

個々の移行で専用 Lua と宣言を削除する。通常グラフとネイティブ差分の保存、再読み込み、プレビュー、両言語の動作、全作品の依存監査を確認する。

## 実装と設定

[標準プリセット一覧](behavior-library.md) と [鬼退治での利用例](../examples/onitaiji-npc.md) を参照。

### モーション引数

PlayMotion 用の actionSlots に `motionForm` を指定できる。`Dynamic` は実行時にモーション名を渡す形式で、Dialogue と AerialFollow が使う。`Single` は固定設定の通常再生でループなしの形式。IdleVariation で選択できる。対象への攻撃やループ再生は休憩用の候補から外れる。

### 帰還通知

Behavior 定義の `signalSlots` にスロット名と表示名を登録する。State で上書きする例は [Cactoro のグラフ](../../Game/OniTaiji/KitGear/StateGraphs/Cactoro.json) にある。

```json
{
  "id": "Return",
  "behavior": "ToyKit.Preset.ReturnHome",
  "implementation": "Lua",
  "signalBindings": {"arrived": "Cactoro.Arrived"}
}
```

C++ の作品定義では `SignalSlot("arrived", "帰還時の通知")` と `BindSignal("arrived", "Cactoro.Arrived")` で宣言・割り当てを行う。発行は `ctx.EmitSignalSlot("arrived")`、Lua では `ctx:emitSignalSlot("arrived")` を使う。スロットが未設定なら発行しない。Self 以外の配送先や必須ペイロードを持つイベントは選べない。到着判定は毎更新行うため、通知を受けて状態を切り替える場合は同じイベントを遷移にも指定する。
