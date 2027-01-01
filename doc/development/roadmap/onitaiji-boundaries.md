# 鬼退治の実装と共通機能の責務

対象は main の `0028fd06`。従来の[共通化計画](onitaiji-reuse.md)の後に加わった複数コライダー、仲間、ボス戦、急斜面を中心に、実装とテストを静的に確認した。以下はレビュー時点の判断。対応結果を末尾の「実装記録」にまとめた。

## 判断基準

- **ToyLib** は座標、形状、運動、時間から結果を返す。判定結果をどの技に利用するかは呼び出し側が決める。
- **ToyKit** はキャラクター、技、陣営、イベント、シーンの概念を使い、複数の利用者が同じ手順で必要とする処理を提供する。
- **Game/OniTaiji** は勝利条件、仲間になる順番、技の選び方、演出、数値を決める。鬼退治の中だけで重複する進行処理はまず作品内でまとめる。
- **ToyKitGear** は型付きデータの編集とプレビューを担当する。新しい調整値を編集対象にする場合は ToyKit の定義、検証、保存、再読込を先に整える。

## このまま維持する境界

| 機能 | 共通側 | 鬼退治側 |
|---|---|---|
| 複数コライダー | ToyLib がボーン追従と形状の接触を処理。[Character](../../../ToyKit/src/KitCharacter/Character.cpp) が同陣営の除外、攻撃区間ごとの重複防止、部位倍率、無敵を処理 | [羅刹丸の定義](../../../Game/OniTaiji/KitGear/Characters/Rasetsumaru.json) の頭部倍率、金棒の有効区間、各ボスの無敵の有無と発光色 |
| AI と攻撃 | [CharacterRuntime](../../../ToyKit/src/KitCharacter/CharacterRuntime.cpp) の状態遷移、[AttackAction](../../../ToyKit/include/KitCharacter/Actions/Combat/AttackAction.h) の開始・中断、対象ハンドル | [行動スクリプト](../../../Game/OniTaiji/KitGear/Scripts/Behaviors/) の技順、咆哮条件、間合い。犬丸の吹き飛ばし、翡翠の三連射、猿吉の棒術 |
| 仲間 | [SceneCharacters](../../../ToyKit/include/KitScene/SceneCharacters.h) の生成・一覧と [EnemyRuntime](../../../ToyKit/src/KitCharacter/Behavior/EnemyRuntime.cpp) の追従・再集合 | [Guardians](../../../Game/OniTaiji/src/Guardians.h) の加入記録、地域別編成、[峠での救済](../../../Game/OniTaiji/src/Field/FieldScene.cpp) の発動条件と配置。現行の再集合は経路探索を保証しない |
| 進行とUI | KitScenario/Phase、KitEvent、KitScenario、KitUI、Inventory が遷移、通知、会話、表示、所持品操作を提供 | 桃3個、雪原10体、師匠との会話、相打ちは敗北、再挑戦時の所持品復元、跳び込み先の警告文。タイトルでの初期化は [GameApp](../../../Game/OniTaiji/src/GameApp.cpp) |
| 山岳 | ToyLib の地形照会、足裏の支持判定、移動制限。ToyKit の配置とキャラクター移動 | [高さマップと材質](../../../Game/OniTaiji/KitGear/Terrain/Mountain.terrain.json)、登山道、山頂の配置と開戦条件 |

## 優先して確認する箇所

### 1. 接地判定と地形抜け防止を分ける（ToyLib）

[SampleFoot](../../../ToyLib/src/Physics/PhysWorld_GroundSample.cpp) は5点中3点の支持を要求する。一方、[StepGravityOnce](../../../ToyLib/src/Physics/GravityComponent.cpp) は支持不足でも中央の地形が歩ける傾斜なら `hasGround = true` に戻す。細い尾根や崖の先端で1点だけでも接地・再ジャンプできる可能性がある。山岳以外にも影響する。現時点ではコード上の懸念で、実機での発生は未確認。

- まず幅の狭い地形を [PhysicsTests](../../../tests/ToyLib/PhysicsTests.cpp) に加え、貫通、接地、ジャンプ可否を別々に観測する。通常の床、45度境界、急斜面への落下、上下に重なる地形も比較する。
- 地表を抜けない補正と、歩行やジャンプを許す条件を区別する。既定の45度は移動と接地で共有する。滑落速度4は現状全作品共通なので、別の操作感が必要になった時点で重力設定にする。
- [MoveUntilWall](../../../ToyKit/src/KitCharacter/Character.cpp) はプレイヤー側で直接制限し、エージェント側は [MoveBy](../../../ToyLib/src/Movement/AgentMoveComponent.cpp) で制限する。後者は地形で止まっても、壁に当たっていなければ MoveUntilWall が成功を返す。実移動量と停止結果をそろえ、ノックバックと攻撃の踏み込みで検証する。ワープ用の SetPosition には経路検査をかけない。

### 2. 犬丸の固有技の対象を限定する（Game、既存APIを再利用）

[Rush](../../../ToyKit/src/KitCharacter/Actions/Movement/RushAction.cpp) は敵・仲間のキャラクター定義に `rush` がある場合に登録する。犬丸の敵版は追尾し、仲間版は初期方向に直進する。設定のない個体に突進を要求するグラフを割り当てると検証で検出する。

味方の4秒の待ち時間は [Cooldown](../../../ToyKit/include/KitGameplay/Cooldown.h) を再利用できる。待ち時間のポインタの有無と突進の種類を切り離す。距離4〜9も [Lua](../../../ToyKit/Assets/Behaviors/RushAndMelee.lua) と C++ で重複している。開始可否を一か所で検証し、Lua は失敗時の追跡・近接を選ぶ。誤割当、対象消滅、再集合を挟んだ再使用、敵版だけの吹き飛ばしを検証する。

### 3. 飛翔体の管理と射線を共通化する（ToyKit と ToyLib）

[PlayerSkills](../../../ToyKit/include/KitCharacter/Skills/PlayerSkills.h) と [ProjectileAttack](../../../ToyKit/src/KitCharacter/Actions/Combat/ProjectileAttackAction.cpp) がそれぞれ発射済みの弾を所有し、更新・回収している。[ProjectileGroup](../../../ToyKit/include/KitGameplay/Projectile/ProjectileGroup.h) は弾の所有権を持たないため、そのままでは代替できない。

1. **ToyKit** で [ProjectileShot](../../../ToyKit/src/KitGameplay/Projectile/ProjectileShot.cpp) の生成後の所有、毎フレーム1回の更新、命中通知、回収を共有する。現状の生成設定はプレイヤー陣営固定。味方の翡翠には正しいが、敵に展開する前に射手の陣営を反映する。既存の差し替え可能な Shot 型、着弾音、弾群の更新順を維持する。
2. **ToyLib** で線分と地形の交差を照会できるようにする。現在は翡翠が0.2間隔で最高面を採るため、細い尾根や上層の床で誤判定し得る。[物理照会](../../../ToyLib/include/Physics/PhysicsQueries.h) の地形グリッドと既存の三角形交差判定の再利用を検討する。キャラクターの歩行用の傾斜制限は射線に流用しない。
3. **ToyKit** で壁、地形、射手自身、キャラクター本体の扱いを組み合わせる。**Game** に羽根の発射位置、狙う部位、発射タイミング、射線が塞がれた際の横移動を残す。桃太郎のロック変更時の直進と、翡翠の対象消失時の中断も別々に維持する。
4. 味方・敵双方の誤爆、発射前後の対象消滅、射手退場、再挑戦、壁・尾根・橋の下をテストする。実際の飛翔中に地形と衝突するかは発射前の射線検査とは別に確認する。

## まず作品内で整理する箇所

| 対象 | 推奨する変更 | 共通側へ移す条件 |
|---|---|---|
| [BossActions](../../../Game/OniTaiji/src/BossActions.h) と [ProjectileAttack](../../../ToyKit/src/KitCharacter/Actions/Combat/ProjectileAttackAction.cpp) | モデル取得とモーション名からのクリップ検索をまとめる。対象保持・解除は既存の AttackAction と役割を照合する。跳び込み予告は作品に残す | 他の技でも同じ失敗処理が必要になれば KitCharacter の定義解決へ |
| [FieldScene](../../../Game/OniTaiji/src/Field/FieldScene.cpp) と [OnigashimaScene](../../../Game/OniTaiji/src/Field/OnigashimaScene.h) | ボスの個体識別、別個体からの死亡通知の除外、未出現の監視を小さくまとめる。加入、ゲージ、勝利演出、相打ちの優先順は各シーンで決める | 別作品でも同じ監視が必要になれば KitScene へ。全ボス共通の基底シーンは保留 |
| FieldScene の道具・魔法 | 個体IDで選択し、実行時に対象と使用可否を再確認する処理を作品内で共有。文言とメニュー構成は維持 | 別作品の選択 UI と共通の操作が確認できた場合のみ KitUI へ |
| [CollisionRules の既定値](../../../ToyLib/include/Physics/CollisionRules.h) | 陣営別の押し戻し規則は ToyKit 寄りだが現状は差し替え可能。今回の移設は保留 | ToyLib 単体利用者の既定動作を検証し、KitCharacter 用の設定を分ける必要が生じた時点で再検討 |

## 推奨する実施順

最初に地形の回帰テストと犬丸の誤割当テストを独立して追加する。次に射線と弾の管理を別々の変更として検証する。最後に作品内の重複を整理する。既存の [CharacterWorkflow](../../../tests/Smoke/CharacterWorkflow.cpp) と [OniTaijiEventSmoke](../../../tests/Smoke/OniTaijiEventSmoke.cpp) で各技、山岳往復、加入、鬼ヶ島の再挑戦を確認する。今回のレビューでは新しい共通基底クラス、データ形式変更、既存データの移行は提案しない。


## 実装記録

| Phase | 担当と結果 |
|---|---|
| 1 | ToyLib の尾根のテストで一点支持でも接地していたことを再現。地表への押し戻しと接地を分離した。ToyKit は移動後の座標で踏み込みの停止を確認する。 |
| 2 | 鬼退治の犬丸の突進を定義IDとロールで制限。別個体への誤割当をテストした。味方版は Cooldown を再利用し、距離4〜9の検査は C++ に集約した。 |
| 3 | ToyLib の TerrainCollision::CastSegment で地形の両面と線分を照合。[ClearAttackPath](../../../ToyKit/include/KitCharacter/Combat/AttackPath.h) を3人の技で共有した。通常飛行の弾は中心の移動線分を検査する。弾群の配置中と直接の座標指定は対象外。 |
| 4 | 桃太郎と翡翠が [ProjectileShots](../../../ToyKit/include/KitGameplay/Projectile/ProjectileShots.h) で弾を管理。射手の陣営を引き継ぎ、敵弾の同陣営除外、命中通知、回収をテストした。射手には陣営が一つ必要。 |
| 5 | 鬼退治の固有技は[キャラクター定義のモーションキー](../../toykit/action-presets.md)でクリップを指定する。FieldScene でボス個体の照合と未出現の監視を共有。道具・魔法の対象は一覧表示時と確定時に同じ条件で検査する。 |

ボスの勝敗、仲間の加入条件、峠での合流、技のタイミングと回復メッセージは鬼退治に残した。既定の衝突ルールやデータ形式の変更は行っていない。
