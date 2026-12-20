# ToyKit の定義と入力経路

[再整理計画](toykit-desc.md)の基準は 178dc470。まず Kit の利用者が指定したい内容を決め、それを保存できる JSON を設計する。Phase 1 の観測結果をもとに、型名、参照先と検証経路を Phase 3.6.1 時点に更新した。表中の「必須」は現行 JSON の読み込み条件に限る。C++ の初期値は、単独で有効な定義を作れる保証ではない。

## 入力経路の対称性

同じ値を明示した場合と、省略した場合を分けて比較する。型の統一だけでは、入力時の補完や保存時の情報欠落は解消しない。

| 対象 | 共通に扱える範囲 | 残る差と次の検証 |
|---|---|---|
| 配置 | 海でも衝突・範囲算入・色を明示できる | Phase 3.1 で省略時の解決を統一。保存後の種別変更でも明示値を保持。Phase 3.2 で配置全体の意味検証を共通化 |
| 環境 | 空と自動照明を独立に明示できる | Phase 3.3 で未指定時だけ空に追従。上書き保存で明示指定を解除できる |
| 音声 | Stop と Continue はモードのみ、Play はモードと曲で指定できる | Phase 3.4 で固定の既定値を統一。モード変更時も曲と調整値を保持 |
| HUD | widget なしと空の widget を区別して保存できる | Phase 3.5 で固定の既定値を省略。空の widget、固定の空文字、明示した pivot を保持 |
| キャラクター | 4 役でモーション、設定値、生成時 HP と初期状態を比較。非戦闘 Player は既定 HP で一致 | 非戦闘 Player の HP を 73 にすると直接生成は 73、保存後は 30。3.6.2 で HP 管理を作品側へ移す |

## 最初に決めること

| Kit で表したい意図 | 現状の差 | 次の判断 |
|---|---|---|
| 地形の種類と必要な上書きだけを指定する | 3 項目の未指定と明示値を分離済み | 保存時の未指定の維持を Phase 4 でも確認する |
| 空を選び、必要なら照明を個別に指定する | 明示した Auto と Manual は空の変更後も保持 | Phase 4 で空の保存形式を点検する |
| 曲を停止する | C++ と JSON で Stop のみ指定可能 | 保存済みの曲と音量は Play に戻すまで適用しない |
| HUD の枠だけを置く、または標準部品を作る | widget の未指定と空指定で生成の有無が変わる | Gear の上書き保存で既定に戻したスタイルを削除済み |
| キャラクターの役割と能力を指定する | 戦闘の有無、HP 表示の設定値、ロックオンは独立。非戦闘でも保持する値がある | 実際の表示条件とデータの初期値を分ける。役割変更時の補完を実行仕様に含めるか決める |

## 公開型の棚卸し

[ToyKit/include](../../../ToyKit/include) の名前が Desc で終わる構造体は Phase 1 で 27 件、Phase 2.7 で入れ子を含めて 40 件。下表は Phase 2.7 時点の用途別一覧。型名だけで保存対象を決めない。

| 用途 | 型 |
|---|---|
| シーン配置 | SceneLayoutDesc、PlacementDesc、MarkerDesc、GroundDesc、Background2DDesc、SpawnerDesc、SpawnPointDesc |
| 環境・音声 | EnvironmentDesc、TimeDesc、WeatherDesc、LightingDesc、FogDesc、SceneAudioDesc |
| キャラクター定義・制御 | CharacterDesc、AppearanceDesc、VisionDesc、CombatDesc、MotionDesc、PlayerControlDesc、PlayerSpawnDesc、NPCTalkDesc |
| 行動・戦闘 | CompanionDesc、ChaseBehaviorDesc、FleeBehaviorDesc、TargetingDesc、CombatBehaviorDesc |
| オブジェクト・生成管理 | StaticObjectDesc、EffectActorDesc、LifecycleDesc |
| ゲーム処理 | ProjectileDesc、ProjectileMotionDesc、InteractionDesc、EventTriggerComponent::Desc |
| 会話・シナリオ | DialogueShotDesc、ScenarioDesc |
| UI | HudLayoutDesc、HudSlotDesc、HudGaugeDesc、PauseMenuDesc、ResultDesc |

今回の詳細対象はシーン初期化で受け取る配置・環境・音声・HUD・キャラクター。SceneAudioDesc、HudLayoutDesc も含める。ScenarioDesc は ParseScenario と Play を持つ別の定義。ObjectData、SceneCaptureData、ParticleDefinition、TerrainAsset など参照先の独自形式は各定義の境界で扱う。生成用の型やコールバックを一律に JSON 化しない。

## 配置

[SceneLayoutDesc](../../../ToyKit/include/KitScene/SceneLayoutDesc.h) を DefineWorld から SetLayout に渡す。[SetLayout](../../../ToyKit/src/KitScene/IScene_Layout.cpp) と [ParseSceneLayout](../../../ToyKit/src/KitScene/SceneLayoutDocument.cpp) は、配置を適用する前に [ValidateSceneLayout](../../../ToyKit/src/KitScene/SceneLayoutValidation.cpp) で数値、パス、役割別の制約、ID の重複と参照を検査する。JSON の型、必須キー、指定の有無で決まる制約は読み込み時に検査する。[Gear Layout](../../../ToyKitGear/src/GearEditor/Layout) は LayoutDraft を JSON に変換し、診断と保存時に同じ検証を通す。ファイルの競合検出は SceneLayoutDocument が担う。作品固有の検査やアセットの存在確認は従来どおりシーンの診断で行う。

| Desc の項目と初期値 | 現行 JSON の表現・省略 | Gear の操作と制約 |
|---|---|---|
| grounds は空。GroundDesc の model、terrain、planeSize は未指定 | ground 配列。各要素は model、terrain、planeSize のいずれか一つ | StagePanel で追加。terrain は .terrain.json、planeSize は正 |
| position は原点、rotation は単位回転、scale と axisScale は等倍 | position、rotation は度数の XYZ、scale は三軸で axisScale に入る。単一倍率 scale に直接対応するキーはない | 地形の変換。平面の rotation と scale は JSON で禁止 |
| collision、autoPlayArea、planeColor は未指定。ResolveCollision、ResolveAutoPlayArea、ResolvePlaneColor で解決 | collision、playArea、color。通常は true、Auto、白。ocean が true なら false、None、RGB (0.015, 0.12, 0.26) | 新規追加時は 3 項目とも未指定。Default と Override Color で明示指定を解除できる |
| ocean は false。波の強さ 0.22、速度と倍率 1、風向 0、反射 0.75、日光 1 | ocean は平面専用。shallowColor、waveStrength、waveSpeed、waveScale、windAngle、reflectionStrength、sunGlitterStrength は省略可 | 海面編集。waveScale は正。深い部分の色は planeColor |
| oceanSettings.shore の深度色と泡は無効 | depthColor、depthRange、foamEnabled、foamWidth、foamSpeed、foamStrength、foamColor は平面直下。省略可 | 海岸編集。深度範囲と泡幅は正、泡強度は 0〜1 |
| playArea は未指定で地形から算出 | 指定時は min、max の XZ 二要素が必須 | 自動と手動の切替。各軸 min < max |
| player は任意。staticObjects、particles、npcs、companions は空 | 各配置の position は必須。type は player だけ省略可 | LayoutInspector で種類・位置を編集。player の省略時はゲーム側の指定を参照 |
| PlacementDesc は単位回転、onTop は false、scale は未指定 | yaw は Y 軸の度数のみ、onTop と正の scale は任意 | yaw、接地、倍率。任意の Quaternion をそのまま保存できない |
| patrolGroup は空、patrolSpeed は 2。targetId と captureId は空、captureTarget は Player、worldSurface は未指定 | npcs の巡回設定、対象 ID、staticObjects の Capture 用設定。省略可 | 巡回・キャプチャ編集。参照先、ID 重複、速度を検査 |
| markers は空。yaw と wait は 0、group と route は未指定 | id と position は必須。route 指定時は to が必須。period は 6 秒、phase は 0 度 | マーカー編集。重複、自己参照、終点欠落を拒否 |
| spawners は空。SpawnerDesc の respawnDelaySec にメンバ初期値なし | type、respawnDelaySec、points が必須 | 敵の出現設定。単純なデフォルト初期化で待ち時間を読み出さない |
| SpawnPointDesc は onTop が false、maxAlive が 1、radius が 3、待ち時間は種類から継承 | position と onTop は必須。他は任意 | 地点ごとに上書き・待ち時間の継承。maxAlive は正整数 |
| nameBoard の距離は両方 0。background2D は無効、空、Cover | 指定時は nameBoard の maxDistance、fadeDistance、background2D の enabled、texture、fit が必須 | 名前表示距離と背景を編集。距離は非負、fit は列挙値 |
| postEffect は 2 段、アニメーションなし | 指定時は stage0 と stage1 に type、intensity または animation。後者は start、end、duration が必須、loop と pingPong は false | 効果とアニメーションを編集。強度 0〜1、時間は正 |

## 環境と音声

DefineEnvironment で SetEnvironment と SetAudio を個別に呼ぶ。[EnvironmentDesc](../../../ToyKit/include/KitScene/SceneEnvironment.h) の値検査は [ValidateEnvironment](../../../ToyKit/src/KitScene/EnvironmentJson.cpp) を共有し、Environment.json は DecodeEnvironment が読む。[SceneAudioDesc](../../../ToyKit/include/KitScene/SceneAudio.h) は [SceneAudio](../../../ToyKit/src/KitScene/SceneAudio.cpp) の InitFromCode と Reload が Valid を共有する。ファイルの必須キーは各デコーダで別に検査する。

| Desc の項目と初期値 | 現行 JSON の表現・省略 | [Environment](../../../ToyKitGear/src/GearEditor/Environment)・[AudioPanel](../../../ToyKitGear/src/GearEditor/AudioPanel.cpp) |
|---|---|---|
| time.hour 12、time.minute 0、time.running は true、time.scale は 60、time.restoreOnExit は false | time 内で hour、minute、running、timeScale は必須。restoreOnExit は省略可 | 時刻、進行、倍率、退場時の復元。停止と倍率ゼロは別に保持 |
| weather.type は晴れ、weather.intensity は 1、weather.overlay は true | weather.type と overlay は必須、intensity は任意 | 天候、強度、画面効果を編集 |
| sky は Weather、space は SpaceDomeSettings の初期値 | sky 指定時は type が必須。starDensity、starBrightness、nebulaStrength、rotationSpeed は任意。sky 省略時は weather.dome を読む | 空の種類、星と星雲、回転を編集 |
| lighting.automatic は未指定。ResolveAutomaticLighting() は Weather のときだけ既定で true。lighting.ambient は各 0.5、lighting.intensity は 1 | lighting.automatic 省略時は sky が Weather の場合だけ true。ambient と directional の position、target、diffuse、specular、intensity は必須 | Default、Auto、Manual から選ぶ。手動光源の位置と目標は異なる必要がある |
| fog.base の近距離 0.00001、遠距離 100、色は各 0.5。fog.distanceScale は 1、fog.weatherEnabled は false | fog の near、far、color は必須。distanceScale、weatherEnabled は任意 | 基準距離と天候補正を別に編集 |
| lighting.pointLights は空。各 EnvironmentLight は有効 | 空でもルート直下の pointLights 配列は必須。各要素は name、enabled、position、color、intensity、radius、attenuation の constant、linear、quadratic が必須 | 点光源編集。件数上限と数値を検査 |
| particles は空。ParticleRef の offset は原点、scale は 1、followCamera は false | particles は任意。要素の type は必須、残りは省略可 | ParticleEditor。ID と正の倍率を検査 |
| mode は Continue、file は空、volume は 1、fadeInSec は 0 | bgm.mode は必須。Play のみ file も必須。volume と fadeInSec は省略時に Desc の初期値を使用 | Stop と Continue では曲の入力欄を隠す。Play は曲が必要。音量 0〜1、フェードは非負 |

## HUD

DefineUI の SetHudLayout と [ParseHudLayout](../../../ToyKit/src/KitUI/HUD/HudLayoutDesc.cpp) が ValidateHudLayout を使う。[HudLayoutDesc](../../../ToyKit/include/KitUI/HUD/HudLayoutDesc.h) は表示定義。シーンから HUD への割り当て、保存先、原文は HudAssignment が管理する。[HudEditor](../../../ToyKitGear/src/GearEditor/HUD) は HudLayoutJson で保存する。

| Desc の項目と初期値 | 現行 JSON の表現・省略 | Gear の操作と制約 |
|---|---|---|
| id は空、slots は空。HudSlotDesc の type は Panel | version 1、id、slots が必須。各要素は id、type、layout が必須 | 階層編集。ID は一意。children は Panel、Image、MessageBox に限定 |
| anchor は TopLeft、pivot は anchor に追従、stretch は None、各寸法は 0 | layout.size が必須。他に anchor、pivot、offset、stretch、stretchMargin | 親を基準に配置。pivot の未指定は固定座標と区別 |
| widget は未指定。指定時は標準フォントとサイズ、白、不透明、text なし | widget の省略は実体なし。空オブジェクトは標準部品。font、fontSize、color、alpha、text は任意 | Create widget で生成を切替。text 未指定ならゲームから更新。label は Gauge 専用 |
| texture、captureId、capturePreset は空、drawOrder は 100 | Image の参照元と描画順は任意 | 画像とキャプチャの参照元を選択。排他条件を検査 |
| nineSlice は無効、各辺 24、cornerScale は 1 | nineSlice を書く場合は border が必須。enabled の省略は true | 分割と角倍率を編集。未指定と空指定は同じにならない |
| message の背景と枠は有効、余白は各 16、textOffset は 0 | MessageBox の showBackground、showBorder、textOffset は任意。padding 指定時は topLeft、bottomRight が必須 | 背景、枠、余白を編集 |

## キャラクター

作品定義は [CharacterDesc](../../../ToyKit/include/KitCharacter/CharacterDesc.h)。DefineWorld で RegisterPlayer に渡すと ID と Player ロールを検査する。StarRelay の NPC は登録した生成関数から CreateNPC に渡す。[CharacterFactory](../../../ToyKit/include/KitCharacter/CharacterFactory.h) が生成用の CharacterCreateInfo に変換する。生成設定は [CharacterCreateInfo.h](../../../ToyKit/include/KitCharacter/CharacterCreateInfo.h) に分離した。

ファイルは [CharacterFile.cpp](../../../ToyKit/src/KitCharacter/CharacterFile.cpp) の Decode が形式と範囲、UsesMotion が必要なモーションを判定する。編集は Gear のゲーム内パネルとは別の [Studio CharacterDesigner](../../../tools/Studio/CharacterDesigner) が担当し、SaveCharacter を使う。

| 定義の項目と初期値 | 現行 JSON の表現・省略 | Designer の操作と制約 |
|---|---|---|
| id、name、model は空、role は None、stateGraph は空 | version 13、id、name、model、role が必須。stateGraph は任意 | 作品内 ID、モデル、役割、行動を設定。行動グラフは別定義 |
| markers は空、footstepSound は空、footstepVolume は 1、enableGroundPose は false | markers は任意。各 id、position は必須。足音と接地の 3 キーは必須 | MarkerPanel、AppearancePanel。マーカーの重複、音量を検査 |
| scale は 1、yaw は 180、body の offset は原点、scale は各 1 | scale、yaw、body.offset、body.scale が必須 | モデル倍率、向き、当たり判定。モデル倍率は 0.1〜6 |
| vision.fov は 60 度、vision.distance は 15、vision.nearDistance は 4、vision.requireLOS は false | vision の fov、distance、nearDistance、requireLOS が必須 | 視野・距離・遮蔽判定を設定 |
| appearance の font、candidateTexture、lockedTexture、rootBone は空、fitToGroundPlane は true、toon は false、contour は 1 | appearance 内で各キー必須 | 外見と接地。空パスの指定とキー欠落は別 |
| fontSize は 40、nameColor は赤、nameHeight は 4、useSceneNameBoard と showHpOnNameBoard は true、nameMaxDistance と nameFadeDistance は 0 | いずれも appearance 内で必須 | Show HP の編集は戦闘ありのとき。非戦闘でも設定値は保持される |
| combat.enabled は true、combat.hp は 30、combat.hitParameters は空、combat.despawnOnDeath は true | combat の欠落は **戦闘なし**。hitParameters は省略可能。combat 指定時は hp、attack の offset と scale、despawnOnDeath、knockback の enabled、distance、duration が必須 | CombatRequirementFor を共有。None と NPC は不可、Player は任意、Enemy と Companion は必須 |
| motions は MotionDesc、player.motions は PlayerMotions。両方にある idle も独立 | motions は対象ロール・戦闘に応じてキー必須。Player は player.motions の全割り当ても必須 | 非 Player 読込時にロール変更用の player.motions を補完。実行仕様と編集支援の境界を見直す |
| player.lockOn は true、breakDistance は 35、lostGraceSec は 0.7、orbitWallCollision は true、followWallCollision は false | Player は player.lockOn の enabled、breakDistance、lostGraceSec が必須。壁判定 2 項目は省略可 | ParametersPanel。ロックオンとカメラの壁判定を個別に設定 |

## ステータスの移行対象

Phase 3.6.2a の調査結果。以下は移行前の動作と依存先。

- [Character](../../../ToyKit/src/KitCharacter/Character.cpp) は OnAttackReceived の後で自ら HP を減らし、減少した場合だけ近接攻撃元へ OnAttackHit を通知する。既存通知にゲーム側の減算を追加すると二重適用になる。無効化・命中のみ・ダメージ確定を分けて検証する。[Projectile](../../../ToyKit/src/KitProjectile/Projectile.cpp) の攻撃元と命中経路も対象。
- [CharacterRuntime](../../../ToyKit/src/KitCharacter/CharacterRuntime.cpp) は被ダメージ通知と IsDefeated に依存する。[EnemyRuntime](../../../ToyKit/src/KitCharacter/EnemyRuntime.cpp) は HP 比率と死亡時の退場、[TargetSelector](../../../ToyKit/src/KitGameplay/TargetSelector.cpp) は残り HP、CombatBehavior と Routines は負傷状態を参照する。死亡時の入力停止、ロック解除、会話・行動遷移を維持する。
- [OniTaiji](../../../Game/OniTaiji/Studio/Characters) の最大 HP / 攻撃力は Toby と Ninja が 100 / 10、Orc が 50 / 15、Bunny、Cactoro、Dino が 30 / 10。Ninja は死亡後も退場しない。Master と Noriko は非戦闘。[FieldSceneBase](../../../Game/OniTaiji/src/FieldSceneBase.cpp) の HUD と [Toby](../../../Game/OniTaiji/src/Toby.cpp) の被弾・死亡処理も移行する。
- [StarRelay](../../../Game/StarRelay/Scenes/RunScene.cpp) のトゲは残り時間を 3 秒減らす。パルス中・被弾保護中は無効で、重なったトゲも一度だけ処理する。HP による生死判定は不要。
- CharacterPresentation と Designer の AppearancePanel は HP 表示条件が異なる。ParametersPanel、RuntimePreview、CharacterWorkflow、CharacterBench の数値依存を点検する。Kit の定義の往復と、作品側の個体状態の検証を分ける。

## 現行動作を確認するテスト

- [CharacterRoleRequirements](../../../tests/ToyKit/CharacterTests.cpp) で 5 役の戦闘あり・なしを比較する。None は非戦闘の編集用定義。C++ の combat.enabled の初期値と JSON の省略規則の統一は 3.6.3 で扱う。

- [CheckLayoutRoutes](../../../tests/Gear/LayoutTests.cpp) で地形、背景、マーカー経路、プレイヤー、NPC 巡回、スポナーの不正値を比較する。C++ 定義を拒否した場合、既存の Layout.json は適用しない。

- [LayoutTests](../../../tests/Gear/LayoutTests.cpp) で通常平面、海の省略、海の明示指定を比較。C++ と JSON の解決値、Gear 保存後に種別を変更したときの追従を確認する。
- [EnvironmentTests](../../../tests/Studio/EnvironmentTests.cpp) で空と照明指定の全 9 通り、天候による霧の補正、BGM のモード別の最小指定、音量 0 の保持、保存・別名保存・再読込と失敗時の設定保持を確認する。
- [HudEditorTests](../../../tests/Gear/HudEditorTests.cpp) で widget の有無、透明度 0、空文字、固定 pivot、画像参照と会話枠の既定値への復帰を確認する。
- [CharacterDesignerTests](../../../tests/Studio/CharacterDesignerTests.cpp) で C++ 初期値、非戦闘 NPC の保存・再読込、非戦闘 Player の HP の差を確認する。
- [CharacterWorkflow](../../../tests/Smoke/CharacterWorkflow.cpp) で C++ 直接指定、JSON 変換、Designer のファイル編集・再読込を比較する。Player のカメラ壁判定は両方とも既定値を反転して保存漏れを検出する。

差を解消する段階では、該当テストを新しい Desc の仕様に合わせた同等性テストに更新する。差の維持を目的とした互換分岐は設けない。
