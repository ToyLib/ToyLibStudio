# 鬼退治と共通機能の責務再点検（飛行と空中戦）

対象は main の `2be2bffc`。[前回の整理](onitaiji-boundaries.md)を統合した `f92cc915` 以降の4回のマージを中心に、ソース、キャラクター定義、テストを静的に確認した。下記の懸念は新たに実機で再現した不具合ではない。

## 結論

地形との関係は ToyLib、キャラクターが飛行を開始・維持・終了する手順は ToyKit、飛ぶ目的と攻撃の判断は Game に置く。現状の飛行設定を使うのは敵と仲間の翡翠の2定義。共通の移動処理は揃える。三連射や飛行追従の一連の判断は、まず鬼退治の中で整理する。

## 優先して確認する項目

### 1. 横への滑空でも斜面の速度制限を共有する（ToyKit）

[FollowLeader](../../../ToyKit/src/KitCharacter/Actions/Navigation/FollowLeaderAction.cpp) と [AdjustDistance](../../../ToyKit/src/KitCharacter/Actions/Navigation/AdjustDistanceAction.cpp) は [FlightSpeed](../../../ToyKit/src/KitCharacter/Actions/Movement/FlightSpeed.h) で進行方向の勾配と昇降速度から水平速度を制限する。一方、[Glide の登録](../../../ToyKit/src/KitCharacter/Actions/RegisterActions.cpp) は [Strafe](../../../ToyKit/src/KitCharacter/Actions/Movement/StrafeAction.cpp) のクリップを差し替え、円弧上の移動先まで通常の横移動速度で進む。

地形への進入制限は残っている。懸念は斜面を横切る際に高度補正が追いつかず、[Runtime](../../../ToyKit/src/KitCharacter/CharacterRuntime.cpp) が高度安定まで Lua の判断を止めること。横移動が長引くと戦闘飛行の残り時間が減る。現在の速度と勾配では発生しない可能性もある。

- 20 Hz と60 Hzで平地・斜面・崖際を左右両方向に移動し、水平移動量、高度未到達のフレーム数、再照準までの実時間を比較する。昇降速度が小さい定義でも試す。
- 差が出る場合は飛行時だけ円弧の進行方向に応じて角速度を抑える。半径、地上 Strafe、既存の壁・足場制限を維持する。物理層に戦闘用の移動を追加する必要はない。

### 2. 着地後の待ち時間と射撃できない理由を整理する（Game）

[敵版 Lua](../../../ToyKit/Assets/Behaviors/RangedAndMelee.lua) の self.recovery と [AimActions](../../../ToyKit/src/KitCharacter/Actions/Targeting/AimActions.cpp) の recovery はともに1.5秒。Lua は Battle に入り直すと初期化され、C++ は個体に残る。Lua の判断が止まる間も常駐処理は進むため、観察を終える時刻と技が解禁される時刻がずれ得る。

- 時間の管理は既存の個体側 Cooldown に一本化し、Lua は回復中に何をするかだけ決める。技を禁止するだけでは追跡を始めるため、従来のその場での観察も検証する。敵の着地硬直、羽根の再使用待ち、仲間の再離陸前の移動は目的が違うため統合しない。
- [仲間版 Lua](../../../ToyKit/Assets/Behaviors/RangedAndMelee.lua) は WaitForShot で再使用待ちを区別するが、FeatherVolley の開始失敗は横移動の契機になる。飛行時間不足や対象無効でも横移動を選び得る。射線遮断だけ横移動、時間不足は降下、対象消失は状態遷移を優先する。まず鬼退治内で判定を一か所に集める。全 Action の戻り値変更は保留する。
- 着地直後の再交戦、被弾、残り時間不足、遮蔽、対象消失で確認する。敵は初弾の方向固定、仲間は同じ対象を各発で狙い直す仕様を維持する。

### 3. 飛行状態の読み方と終了処理を揃える（ToyKit）

[CharacterRuntime](../../../ToyKit/src/KitCharacter/CharacterRuntime.cpp) には被弾・死亡・退場、状態終了、攻撃中の再集合、着地モーション、空中の仲間の壁・床属性、Lua への状態通知が分散している。敵と仲間の Lua は flight の数値を直接比較する。

- まず ToyKit 内で接地、昇降調整中、目標高度、降下・落下の判定に名前を付ける。Lua の共通ユーティリティから同じ意味で参照できるようにする。追従と戦闘の区別や4秒制限は含めない。
- [EnemyRuntime](../../../ToyKit/src/KitCharacter/Behavior/EnemyRuntime.cpp) が管理する仲間の再集合を、攻撃中に監視するかどうかは現在 leaderDistance という Lua 用のキーの存在に依存する。個体のロールと飛行設定から明示し、表示・観測用のキーとの結合を解く。
- 通常降下と死亡・退場時の高度制御解除を区別する。[状態変更時の継続判定](../../toykit/agent-state-design.md) は既定で降下する仕組みを保つ。Follow から TargetSeen で Battle に移る場合だけ許可する決定は Game に残す。別の飛行キャラクターが必要になるまで StateGraph の項目追加は保留する。

## 維持する境界

| 対象 | 共通側 | 鬼退治に残す内容 |
|---|---|---|
| 物理と地形 | ToyLib の [高度制御](../../../ToyLib/src/Physics/GravityComponent.cpp)、支持面、天井、地形との線分交差。ToyKit の移動・陣営別の衝突属性 | 山岳の登山道、峠での合流位置、飛行中に戦う条件 |
| 定義と編集 | ToyKit の [FlightDesc の読み書き](../../../ToyKit/src/KitCharacter/Definition/CharacterFile.cpp) と [検証](../../../ToyKit/src/KitCharacter/Definition/CharacterValidation.h)、ToyKitGear の [型付き編集](../../../ToyKitGear/Apps/CharacterDesigner/CharacterDesigner.cpp) | 高度・昇降速度の実値、モデルとモーション割り当て |
| 仲間 AI | ToyKit の索敵、陣営、再集合、移動、行動の開始・中断 | [飛行追従](../../../ToyKit/Assets/Behaviors/AerialFollow.lua)の離陸距離、滞空時間、歩行への復帰、犬丸の突進、猿吉の棒術 |
| 攻撃と部位 | ToyLib の形状判定、ToyKit の部位倍率、重複命中防止、[射線](../../../ToyKit/include/KitCharacter/Combat/AttackPath.h)、[弾の所有と回収](../../../ToyKit/include/KitGameplay/Projectile/ProjectileShots.h) | 羽根が狙う部位、発射位置と時刻、弾数、色、威力、羅刹丸の跳び込み予告と技順 |
| 進行 | ToyKit のシーン、編成の生成、イベント、会話、所持品と HUD | [加入順と地域別編成](../../../Game/OniTaiji/src/Guardians.h)、[ボス個体の監視](../../../Game/OniTaiji/src/Field/FieldScene.cpp)、相打ち時の優先順位、再挑戦の復元条件 |

## 共通化を待つもの

- 敵と仲間で重なる滞空、射撃、横移動1回、着地の手順は、上記2の失敗理由を整理してから作品内で共有する。射撃距離や地上戦まで同じ AI にまとめない。
- 射手の退場時に発射済みの弾を消すか、攻撃終了後もどこまで追跡するかは技の仕様。別の射手で同じ接続処理が必要になった段階で ToyKit の弾管理に選択可能な機能として検討する。
- 大型敵の照準は現状 FeatherAim が本体中心に近い被弾部位を選ぶ。他の技も同じ選び方を必要とした時点で KitCharacter に抽出する。全ロックオンの既定動作にはしない。

## 検証の基準

[物理試験](../../../tests/ToyLib/PhysicsTests.cpp)、[定義の往復試験](../../../tests/ToyKit/CharacterTests.cpp)、[遷移試験](../../../tests/Smoke/CharacterRuntimeTests.cpp)、[戦闘試験](../../../tests/Smoke/CharacterWorkflow.cpp)、[シーン試験](../../../tests/Smoke/OniTaijiEventSmoke.cpp)を層ごとに使う。[直近の計測](onitaiji-hisui-follow-volley.md)では距離8の飛行追従から初命中まで20 Hzで1.10秒、60 Hzで0.98秒、地上開始の対オーク・対羅刹丸は各30秒27発命中・81ダメージ。今回の静的レビューでは再計測していない。

## 実施順

1. ToyKit の横滑空と斜面速度制限を検証して統一する。
2. ToyKit の飛行状態、降下と解除、再集合の判断を整理する。
3. 鬼退治で翡翠の着地硬直と射撃できない理由を整理する。
4. 敵と仲間の空中戦の共通手順を鬼退治内で共有する。
5. 戦闘、山岳、鬼ヶ島を回帰検証して結果を記録する。

## 実装記録

| Phase | 変更と確認結果 |
|---|---|
| 1 | ToyKit.Glide の接線方向から FlightSpeed で角速度を制限した。勾配0.75、半径6の左右1ステップで20 Hz・60 Hzとも速度4を維持し、速度14指定時は斜面方向が約6.33になった。地上の Strafe には適用しない。 |
| 2 | CharacterRuntime の飛行状態の読み取りと降下・解除を整理。仲間の監視はロールと飛行設定で判別する。[Flight の定数](../../toykit/lua-utilities.md)を3つの Lua に適用した。 |
| 3 | 敵の着地硬直は個体の recovery のみが計時する。WaitForShot は敵の接地時に観察、仲間の再使用待ちに滞空する。射撃と SeekShotPath は同じ照準判定を使い、射線遮断時だけ横滑空を開始する。 |
| 4 | [RangedAndMelee.lua](../../../ToyKit/Assets/Behaviors/RangedAndMelee.lua) に行動終了、降下、照準、横移動1回と再試行をまとめた。射程、地上戦、敵の方向固定、仲間の再照準は鬼退治側に残した。 |
| 5 | Battle 再入場を挟む着地硬直と、試験用に上昇速度を0.85にした時間不足のケースを追加した。20 Hz・60 Hzとも硬直中の移動・攻撃がなく、硬直後は近接攻撃に復帰した。時間不足では射撃と横滑空を行わず着地した。 |

全体ビルド、CTest（51件成功、モジュールのない6件はスキップ）、OpenGL の GameplaySmoke、CharacterWorkflow、OniTaijiEventSmoke（通常、再加入、山岳、鬼ヶ島）で検証した。距離8の滑空から初命中まで20 Hzで1.10秒、60 Hzで約0.98秒。対オーク・対羅刹丸の地上開始は各30秒27発命中・81ダメージを維持した。加入済みの山岳登山は13.2秒で、鬼ヶ島の再挑戦も完了した。

最初の斜面テストには回転方向の符号の誤りがあり、修正後の値を掲載した。修正前のゲームで目に見える滑空停止を再現したわけではない。斜面での連続した旋回と崖際の横滑空の目視確認は未実施。ToyLib の物理とデータ形式は変更していない。
