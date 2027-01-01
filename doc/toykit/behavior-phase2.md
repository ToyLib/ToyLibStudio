# Phase 2　平常行動と帰還通知

標準プリセットは同じスロットと設定を C++ と Lua で使う。既存の State 名、遷移、実装言語、抽選と判定の順序を維持する。作品固有の名前は作品データに置く。

1. PatrolOrWatch は入場時だけ待機し、経路を優先する。経路がなければ視認時のみ振り向く。Grandfather、Grandmother、Master の Roam を置換する。
2. WanderAndFlee は Bunny の徘徊、警戒、逃走、観察、帰還を一つの State で実行する。ToyKit.Flee の設定を共有し、停止範囲内では徘徊時間を進めない。被弾遷移はグラフに残す。
3. IdleVariation は固定 PlayMotion を最大4枠で選ぶ。待機時間、開始順、反復を調整できる。実行時引数の形式をスロット検証と Designer の候補に反映する。Noriko は休憩 Utility を共有し、威嚇、逃走、巡回を作品側で制御する。再生中断と抽選順を維持する。
4. ReturnHome に任意の arrived スロットを追加する。State の signalBindings で登録済み Self イベントを選ぶ。未設定なら通知しない。Cactoro と GroveSpirit は帰還要求後、距離0.1以下で毎更新 Cactoro.Arrived を発行する。発行回数や遷移優先度を変えない。

個々の移行で専用 Lua と宣言を削除する。通常グラフとネイティブ差分の保存、再読み込み、プレビュー、両言語の動作、全作品の依存監査を確認する。
