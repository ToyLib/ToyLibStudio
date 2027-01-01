# MoveTo プリセット

基準は main の 84cc4644。最初の用途は、会話やイベントで NPC を指定位置まで歩かせ、到着後に次の動作へ進めること。Player・NPC・Enemy・Companion の地上移動で共用する。

## 呼び出し

標準 ID は `ToyKit.MoveTo`、プリセットは `MoveTo`。ロール別の自動登録に追加する。別名は Character v17 の既存の参照形式を使う。

```json
{"id":"Game.WalkToGate","preset":"MoveTo","settings":{}}
```

目的地はシーンごとに変わるため、Behavior が開始時に渡す。以下はステートへの入場処理と更新処理の例。結果に応じた遷移・再試行は Behavior が決める。

```lua
-- 入場時に一度だけ要求する
local result, handle = ctx:request("ToyKit.MoveTo", {
    x = 12, z = -4, speed = 2, stopDistance = 0.2, timeout = 10
})
self.move = handle
self.outcome = result

-- 更新時に結果を回収する
if self.move then
    local status, elapsed, reason = ctx:status(self.move)
    if status ~= "Running" and status ~= "Suspended" then
        self.move = nil
        self.outcome = status == "Failed" and reason or status
    end
end
```

| 引数 | 既定値 | 意味 |
|---|---|---|
| x, z | 必須 | ワールド座標。開始時に固定し、高さは地面と重力に従う |
| speed | 2 | 1 秒あたりの移動量。正数 |
| stopDistance | 0.2 | XZ 平面の到着半径。既存の歩行許容差に合わせて 0.05 以上 |
| timeout | 10 | 実行秒数の上限。正数。ヒットストップ中は進めない |

全項目は有限の数値。Lua の型違い、未知キー、必須項目の欠落は引数エラー。範囲外や開始条件違反は Rejected、未装備は Unavailable。いずれもハンドルなし。C++ からも同じ範囲検証を通す。既に範囲内なら Started とハンドルを返し、最初の更新で移動せず Completed にする。

配置地点からの相対移動は [WalkToOffset](../../ToyKit/src/KitCharacter/Actions/Navigation/WalkToOffsetAction.cpp)、動く対象の追跡は Chase / FollowLeader を引き続き使う。Bunny の徘徊や仲間の追従は切り替えない。初版では同じ XZ の別フロアを区別せず、経路探索、空中移動、到着後の向き指定は扱わない。

## 実行と終了

- [RegisterActions](../../ToyKit/src/KitCharacter/Actions/RegisterActions.cpp) で継続 Action として登録する。Movement、優先度 0、中断可、被弾で中止、Pop 時の自動再開なし。同じ優先度の移動は競合する。Player の自動移動中は Behavior 側で通常入力を止め、手動操作に戻す際は明示的にキャンセルする。
- TryStart は接地、移動可能、胴体コライダー、単発モーションとの競合を確認し、引数を個体の ActionInstance へコピーする。対象や Lua のテーブルを保持しない。移動は Update だけで行う。
- 毎回残距離を測り、移動量を「速度 × 残り時間以内の dt」と「残距離 − 到着半径」の小さい方に制限する。[Character::WalkToward](../../ToyKit/src/KitCharacter/Character.cpp) の向き変更・壁判定を再利用し、移動後の実座標で判定する。半径の境界には浮動小数の許容差を設ける。歩行は Player が run、ほかは wander。終了時は自分の移動モーションだけを解除し、割り込み先の攻撃や被弾モーションを上書きしない。
- [GroundPath::Trace](../../ToyKit/src/KitCharacter/Actions/Navigation/GroundPath.h) は足元コライダーと支持面情報が必要。利用可能な場合は目前の一歩だけを検査し、段差や崖で危険な一歩を止める。支持面情報が初期化されていない場合と遮断を区別する。足場を失ったら移動を止め、重力に任せる。
- 到着を最優先し、次に時間切れ、最後に停滞を判定する。最良残距離が 0.75 秒間改善しない場合は blocked。進捗の閾値は速度に比例させ、低速での誤判定を避ける。最良値からの累積改善で測り、壁際の往復で待機時間がリセットされ続けるのを防ぐ。

| status | reason | Behavior 側の扱い |
|---|---|---|
| Completed | arrived | 次の台詞・動作へ進める |
| Failed | blocked | 通行不能。別の目的地や待機へ切り替える |
| Failed | timeout | 制限時間に達した。演出を打ち切る |
| Cancelled | 既存の中断理由 | ステート退出、被弾、死亡、明示キャンセルなど。自動再要求しない |

[ActionController](../../ToyKit/src/KitCharacter/Actions/ActionController.cpp) は現在 Update の戻り値をそのまま理由名にする。ActionInstance に省略可能な終了理由の取得関数を追加し、通常の Completed / Failed でのみ採用する。空なら従来の StatusName を使う。例外や外部中断の理由を保持する。Finish の戻り値は次に要求する ID 用のため流用しない。ActionPolicy.duration は表示用で、制限時間はインスタンスが管理する。

## 実装手順と検証方針

1. **ToyKit 共通処理**　ActionArgument に MoveTo を末尾追加し既存の数値を維持。ActionRequest と BehaviorContext::Request に型付き MoveToRequest を末尾追加。終了理由を履歴・ctx:status に反映し、既存 Action の理由が変わらないテストを先に追加する。
2. **移動と Lua**　MoveToAction の生成・登録、LuaStateBehavior の引数解析、Lua 型注釈を実装。既存の Offset は省略時に原点を補うため別の引数型を使う。判定は解決済みの引数種別を使い、別 ID でも同じ処理を通す。
3. **ToyKitGear・生成物**　LuaAssist、Behavior Designer の補完、RuntimePreview と Action Lab の単体試行に目的地・速度・半径・時間を追加する。プレビュー初期値は開始位置から X 方向に 2。目的地と到着円、残距離、終了理由を表示する。3 作品の CharacterAPI と BehaviorAPI を再生成し、標準一覧を更新する。
4. **検証**　NPC のテスト用グラフで入場時に一度要求し、到着後に会話へ進むことを確認。20/60 Hz、初期到着、大きな dt、低速、壁・崖、短時間の妨害、時間切れ、被弾、退出、死亡、競合、キャンセル後の再実行、別名、未装備、無効値を検証する。Player と仲間の通常操作復帰、既存 WalkToOffset と追従の回帰も確認する。

影響は ToyKit の Action・Lua と Designer の試行 UI が中心。Character v17 の変更、既存 40 件の移行、作品の Lua・StateGraph の変更、ToyLib の変更は予定しない。標準 ID が増えるため、作品の同名登録の有無と生成 API 差分は確認する。


## 実装と検証結果

- [MoveToAction](../../ToyKit/src/KitCharacter/Actions/Movement/MoveToAction.cpp) が開始時に引数をコピーする。接地前の要求は Rejected。支持面を確認できない間は移動を保留し、停滞時間に含める。到着半径の許容差は 0.0001、進捗とみなす距離は 0.01 と 0.1 秒分の移動量の小さい方。
- [Designer の操作](designers/character.md) では原点にキャラクターを置き、試行用の平面上で移動する。単体試行は初回接地後に要求する。通常のゲームではシーンの地形を使用する。
- [GameplaySmoke](../../tests/Smoke/GameplaySmoke.cpp) で NPC の Lua 要求、到着から Talk への遷移、20/60 Hz、初期到着、低速、大きな dt、時間切れ、壁、崖、一時停止からの再移動、競合、被弾、死亡、退出、キャンセル、引数エラー、別名と未装備を確認した。Designer では NPC・Companion の単体試行と Player の Action Lab を検証した。
- Character v17 のデータ、作品の Behavior・StateGraph、ToyLib に変更はない。3 作品の API 生成物を更新した。
