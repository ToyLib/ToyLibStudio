# ToyKit の定義と入力経路

[再整理計画](toykit-desc.md)の基準は 178dc470。まず Kit の利用者が指定したい内容を決め、それを保存できる JSON を設計する。Phase 1 の観測結果をもとに、型名、参照先と検証経路を Phase 7 時点に更新した。表中の「必須」は現行 JSON の読み込み条件に限る。C++ の初期値は、単独で有効な定義を作れる保証ではない。

## 入力経路の対称性

同じ値を明示した場合と、省略した場合を分けて比較する。型の統一だけでは、入力時の補完や保存時の情報欠落は解消しない。

| 対象 | 共通に扱える範囲 | 保存・解決時の規則 |
|---|---|---|
| 配置 | 海でも衝突・範囲算入・色を明示できる | Phase 3.1 で省略時の解決を統一。保存後の種別変更でも明示値を保持。Phase 3.2 で配置全体の意味検証を共通化 |
| 環境 | 空と自動照明を独立に明示できる | Phase 3.3 で未指定時だけ空に追従。上書き保存で明示指定を解除できる |
| 音声 | Stop と Continue はモードのみ、Play はモードと曲で指定できる | Phase 3.4 で固定の既定値を統一。モード変更時も曲と調整値を保持 |
| HUD | widget なしと空の widget を区別して保存できる | Phase 3.5 で固定の既定値を省略。空の widget、固定の空文字、明示した pivot を保持 |
| キャラクター | 5 役割と戦闘・操作の有無を比較。None は行動未割り当てで保存でき、実行対象外 | 登録がない作品の HP なしと、撃破済みの HP 0 を区別する |

## ファイルを介さない変換 API

| 定義 | JSON から Desc | Desc から JSON |
|---|---|---|
| 配置 | ParseSceneLayout | SceneLayoutJson |
| 環境 | ParseEnvironment | EnvironmentJson |
| 音声 | ParseSceneAudio | SceneAudioJson |
| HUD | ParseHudLayout | HudLayoutJson |
| キャラクター | character::ParseCharacter | character::CharacterJson |

名前空間は toy::kit。ParseSceneLayoutDocument は編集対象のパスと原文も必要な場合に使う。SaveSceneLayout は DefinitionPaths、文書、変更後の SceneLayoutDesc を受け取る。HUD の割り当ては SaveHudAssignment、定義は SaveHudLayout が扱う。

固定項目の未知キーは拒否する。キャラクターの parameters と combat.hitParameters では任意の名前を使える。ファイルを更新する場合、配置・環境・音声は JSON の内容、HUD とその割り当ては読み込み時の原文で競合を確認する。新規保存時は既存ファイルを置き換えない。

## 指定の意図と保存時の注意点

| Kit で表したい意図 | 指定時の動作 | 保存・再編集 |
|---|---|---|
| 地形の種類と必要な上書きだけを指定する | 3 項目の未指定と明示値を分離済み | 保存後に通常平面と海を切り替えても、未指定だけが追従する |
| 空を選び、必要なら照明を個別に指定する | 明示した Auto と Manual は空の変更後も保持 | 空は sky に集約。天候を変更しても空は変わらない |
| 曲を停止する | C++ と JSON で Stop のみ指定可能 | 保存済みの曲と音量は Play に戻すまで適用しない |
| HUD の枠だけを置く、または標準部品を作る | widget の未指定と空指定で生成の有無が変わる | Gear の上書き保存で既定に戻したスタイルを削除済み |
| キャラクターの役割と能力を指定する | ロックオンの既定は戦闘の有無に追従する。HP 表示は独立。非戦闘でも保持する値がある | 実際の表示条件とデータの初期値を分ける。役割変更時は設定の有無だけを調整し、クリップの解決は Kit に委ねる |

## 公開型の棚卸し

[ToyKit/include](../../../ToyKit/include) の名前が Desc で終わる構造体は Phase 1 で 27 件、Phase 3.7 で入れ子を含めて 41 件。下表は Phase 3.7 時点の用途別一覧。型名だけで保存対象を決めない。

| 用途 | 型 |
|---|---|
| シーン配置 | SceneLayoutDesc、PlacementDesc、MarkerDesc、GroundDesc、Background2DDesc、SpawnerDesc、SpawnPointDesc |
| 環境・音声 | EnvironmentDesc、TimeDesc、WeatherDesc、LightingDesc、FogDesc、SceneAudioDesc |
| キャラクター定義・制御 | CharacterDesc、AppearanceDesc、VisionDesc、CombatDesc、MotionDesc、PlayerMotionDesc、PlayerControlDesc、PlayerSpawnDesc、InteractionSpec |
| ローカルライト | LocalLightDesc、CharacterLightDesc |
| 行動・戦闘 | CompanionDesc、ChaseBehaviorDesc、FleeBehaviorDesc、TargetingDesc、CombatBehaviorDesc |
| オブジェクト・生成管理 | StaticObjectDesc、EffectActorDesc、LifecycleDesc |
| ゲーム処理 | ProjectileDesc、ProjectileMotionDesc、InteractionDesc、EventTriggerComponent::Desc |
| 会話・シナリオ | DialogueShotDesc、ScenarioDesc |
| UI | HudLayoutDesc、HudSlotDesc、HudGaugeDesc、PauseMenuDesc、ResultDesc |

今回の詳細対象はシーン初期化で受け取る配置・環境・音声・HUD・キャラクター。SceneAudioDesc、HudLayoutDesc も含める。ScenarioDesc は ParseScenario と Play を持つ別の定義。ObjectDesc、SceneCaptureDesc、ParticleEffectDesc、TerrainDesc など参照先の独自形式は各定義の境界で扱う。生成用の型やコールバックを一律に JSON 化しない。

## 配置

[SceneLayoutDesc](../../../ToyKit/include/KitScene/SceneLayoutDesc.h) を DefineWorld から SetLayout に渡す。[SetLayout](../../../ToyKit/src/KitScene/IScene_Layout.cpp) と [ParseSceneLayout](../../../ToyKit/src/KitScene/SceneLayoutDocument.cpp) は、配置を適用する前に [ValidateSceneLayout](../../../ToyKit/src/KitScene/SceneLayoutValidation.cpp) で数値、パス、役割別の制約、ID の重複と参照を検査する。JSON の型、必須キー、指定の有無で決まる制約は読み込み時に検査する。[Gear Layout](../../../ToyKitGear/src/GearEditor/Layout) は LayoutDraft の SceneLayoutDesc を診断と保存に直接渡す。ファイルの競合検出は SceneLayoutDocument が担う。作品固有の検査やアセットの存在確認は従来どおりシーンの診断で行う。

| Desc の項目と初期値 | 現行 JSON の表現・省略 | Gear の操作と制約 |
|---|---|---|
| grounds は空。GroundDesc の model、terrain、planeSize は未指定 | ground 配列。各要素は model、terrain、planeSize のいずれか一つ | StagePanel で追加。terrain は .terrain.json、planeSize は正 |
| position は原点、rotation は単位回転、scale と axisScale は等倍 | rotation は Quaternion [x,y,z,w]、scale は均一倍率、axisScale は三軸倍率 | 地形の変換。平面の回転は単位回転、倍率は等倍だけを許可。モデル・生成地形では平面色と既定値以外の海面設定を拒否 |
| collision、autoPlayArea、planeColor は未指定。ResolveCollision、ResolveAutoPlayArea、ResolvePlaneColor で解決 | collision、playArea、color。通常は true、None、白。ocean が true なら false、None、RGB (0.015, 0.12, 0.26) | 新規追加時は 3 項目とも未指定。Default と Override Color で明示指定を解除できる |
| `GroundDesc::cameraFloor` は未指定。`ResolveCameraFloor()` で解決 | `cameraFloor` は `planeSize` のある地形専用。省略時は Ocean で true、通常の Plane で false | Stage → Ground → Camera Floor で Default / On / Off を選択。Collision と独立して Orbit / Follow の視点を平面の高さ + 0.1 以上に保つ |
| ocean は false。波の強さ 0.22、速度と倍率 1、風向 0、反射 0.75、日光 1 | ocean は平面専用。shallowColor、waveStrength、waveSpeed、waveScale、windAngle、reflectionStrength、sunGlitterStrength は省略可 | 海面編集。waveScale は正。深い部分の色は planeColor |
| oceanSettings.shore の深度色と泡は無効 | depthColor、depthRange、foamEnabled、foamWidth、foamSpeed、foamStrength、foamColor は平面直下。省略可 | 海岸編集。深度範囲と泡幅は正、泡強度は 0〜1 |
| playArea は未指定で地形から算出 | 指定時は min、max の XZ 二要素が必須 | 自動と手動の切替。各軸 min < max |
| player は任意。staticObjects、particles、npcs、companions は空 | 各配置の position は必須。type は player だけ省略可 | LayoutInspector で種類・位置を編集。player の省略時はゲーム側の指定を参照 |
| PlacementDesc は単位回転、onTop は false、scale は未指定 | rotation は [x,y,z,w]、onTop と正の scale は任意 | 角度、接地、倍率。角度を編集した場合だけ Quaternion に変換 |
| patrolGroup は空、patrolSpeed は 2。targetId と captureId は空、captureTarget は Player、worldSurface は未指定 | npcs の巡回設定、対象 ID、staticObjects の Capture 用設定。省略可 | 巡回は NPC 専用。巡回先なしの速度変更、Capture 以外の撮影設定、プレイヤーの targetId は共通検証で拒否 |
| markers は空。yaw と wait は 0、group と route は未指定 | id と position は必須。route 指定時は to が必須。period は 6 秒、phase は 0 度 | マーカー編集。重複、自己参照、終点欠落を拒否 |
| spawners は空。SpawnerDesc の respawnDelaySec は 10 秒 | type、points が必須。待ち時間は省略可 | 地点で未指定なら種類の待ち時間を継承。明示した 0 秒を保持 |
| SpawnPointDesc は onTop が false、maxAlive が 1、radius が 3、待ち時間は種類から継承 | position と onTop は必須。他は任意 | 地点ごとに上書き・待ち時間の継承。maxAlive は正整数 |
| nameBoard の距離は両方 0。background2D は無効、空、Cover | 指定時は nameBoard の maxDistance、fadeDistance、background2D の enabled、texture、fit が必須 | 名前表示距離と背景を編集。距離は非負、fit は列挙値 |
| postEffect は 2 段、アニメーションなし | 指定時は stage0 と stage1 に type、intensity または animation。後者は start、end、duration が必須、loop と pingPong は false | 効果とアニメーションを編集。強度 0〜1、時間は正 |

## 環境と音声

DefineEnvironment で SetEnvironment と SetAudio を個別に呼ぶ。[EnvironmentDesc](../../../ToyKit/include/KitScene/EnvironmentDesc.h) の値検査は [ValidateEnvironment](../../../ToyKit/src/KitScene/EnvironmentJson.cpp) を共有し、Environment.json は DecodeEnvironment が読む。[SceneAudioDesc](../../../ToyKit/include/KitScene/SceneAudioDesc.h) は SceneAudio::Apply で検証する。音声の保存と再読み込みは SceneEditingSession が担当する。ファイルの必須キーは各デコーダで別に検査する。

| Desc の項目と初期値 | 現行 JSON の表現・省略 | [Environment](../../../ToyKitGear/src/GearEditor/Environment)・[AudioPanel](../../../ToyKitGear/src/GearEditor/AudioPanel.cpp) |
|---|---|---|
| time.hour 12、time.minute 0、time.running は true、time.scale は 60、time.restoreOnExit は false | hour、minute、running、scale、restoreOnExit を個別に省略可 | 時刻、進行、倍率、退場時の復元。停止と倍率ゼロは別に保持 |
| weather.type は晴れ、weather.intensity は 1、weather.overlay は true | type、overlay、intensity を個別に省略可 | 天候、強度、画面効果を編集 |
| sky は Weather、space は SpaceDomeSettings の初期値 | sky は Weather / None / Space。space は星と星雲の設定。各項目を省略可 | 空の種類、星と星雲、回転を編集 |
| lighting.automatic は未指定。ResolveAutomaticLighting() は Weather のときだけ既定で true。lighting.ambient は各 0.5、lighting.intensity は 1 | automatic は未指定時だけ sky に追従。ambient、sun、intensity は独立に省略可 | Default、Auto、Manual から選ぶ。手動光源の位置と目標は異なる必要がある |
| fog.base の近距離 0.00001、遠距離 100、色は各 0.5。fog.distanceScale は 1、fog.weatherEnabled は false | base 内で near、far、color を指定。distanceScale、weatherEnabled は base の外。各項目を省略可 | 基準距離と天候補正を別に編集 |
| lighting.localLights は空 | 各要素は LocalLightDesc。type は Point または Spot | 登録数に上限なし。カメラごとに Point と Spot 合計16灯を選別 |
| particles は空。ParticleRef の offset は原点、scale は 1、followCamera は false | particles は任意。要素の type は必須、残りは省略可 | ParticleEditor。ID と正の倍率を検査 |
| mode は Continue、file は空、volume は 1、fadeInSec は 0 | mode 省略時は Continue。Play のみ file が必須。volume と fadeInSec は省略時に Desc の初期値を使用 | Stop と Continue では曲の入力欄を隠す。Play は曲が必要。音量 0〜1、フェードは非負 |

## ローカルライト

| Desc の初期値 | JSON と保存規則 | 編集・実行時の扱い |
|---|---|---|
| `LocalLightDesc` は Point、enabled は true、色は白、強度は 3、半径は 28 | `type` は `Point` または `Spot` を明記 | 環境はワールド座標、取り付け時は親のローカル座標 |
| position は原点、target は (0, −1, 0)、内角は 20 度、外角は 30 度 | Spot の target は position と異なる点。角度は中心軸からの半角で 0 ≤ innerAngle ≤ outerAngle ≤ 90 | Position と Target の両方が取り付け先に追従 |
| castShadow は false | Spot で true のときだけ保存 | メイン視点で選別された16灯のうち、影を指定した上位2灯に適用。優先順は距離を半径で割った値の昇順 |
| `CharacterLightDesc::bone` は空 | `bone` と `light` を組にし、light に LocalLightDesc を格納 | 空なら Actor 基準。指定ボーンがない間は消灯 |

[作品の既定値の JSON 例](../../reference/toykit/10-kit-defaults.md#環境とキャラクターのライトを指定する) と同じ設定を C++ で作る例。

```cpp
toy::kit::ProjectDefaults defaults;
defaults.environment.lighting.localLights.push_back({
    .name = "StageSpot",
    .type = toy::kit::LocalLightType::Spot,
    .position = Vector3(0, 5, 0),
    .target = Vector3::Zero,
    .radius = 10.f,
    .innerAngle = 12.f,
    .outerAngle = 24.f,
    .castShadow = true
});
defaults.character.appearance.lights.push_back({
    .bone = "sword",
    .light = {.name = "SwordHit", .type = toy::kit::LocalLightType::Point, .enabled = false}
});
const auto json = toy::kit::ProjectDefaultsJson(defaults);
```

## HUD

DefineUI の SetHudLayout と [ParseHudLayout](../../../ToyKit/src/KitUI/HUD/HudJson.cpp) が `HudLayoutDesc::Validate()` を使う。[HudLayoutDesc](../../../ToyKit/include/KitUI/HUD/HudLayoutDesc.h) は表示定義。シーンから HUD への割り当て、保存先、原文は HudAssignment が管理する。[HudEditor](../../../ToyKitGear/src/GearEditor/HUD) は SaveHudLayout を通して Kit と同じ形式で保存する。

| Desc の項目と初期値 | 現行 JSON の表現・省略 | Gear の操作と制約 |
|---|---|---|
| id は空、slots は空。HudSlotDesc の type は Panel | version 1、id、slots が必須。各要素は id、type、layout が必須 | 階層編集。ID は一意。children は Panel、Image、MessageBox に限定 |
| anchor は TopLeft、pivot は anchor に追従、stretch は None、各寸法は 0 | layout.size が必須。他に anchor、pivot、offset、stretch、stretchMargin | 親を基準に配置。pivot の未指定は固定座標と区別 |
| widget は未指定。指定時は標準フォントとサイズ、白、不透明、text なし | widget の省略は実体なし。空オブジェクトは標準部品。font、fontSize、color、alpha、text は任意 | Create widget で生成を切替。text 未指定ならゲームから更新。label は Gauge 専用 |
| texture、captureId、capturePreset は空、drawOrder は 100 | Image の参照元と描画順は任意 | 画像とキャプチャの参照元を選択。排他条件を検査 |
| nineSlice は無効、各辺 24、cornerScale は 1 | nineSlice を書く場合は border が必須。enabled の省略は true | 分割と角倍率を編集。未指定と空指定は同じにならない |
| message の背景と枠は有効、余白は各 16、textOffset は 0 | MessageBox の showBackground、showBorder、textOffset は任意。padding 指定時は topLeft、bottomRight が必須 | 背景、枠、余白を編集 |

## キャラクター

作品定義は [CharacterDesc](../../../ToyKit/include/KitCharacter/Definition/CharacterDesc.h)。DefineWorld で RegisterPlayer に渡すと ID と Player ロールを検査する。StarRelay の NPC はMakeNPCFactory で生成関数を登録する。[CharacterFactory](../../../ToyKit/include/KitCharacter/CharacterFactory.h) が生成用の CharacterCreateInfo に変換する。生成設定は [CharacterCreateInfo.h](../../../ToyKit/include/KitCharacter/CharacterCreateInfo.h) に分離した。

ファイルは [CharacterFile.cpp](../../../ToyKit/src/KitCharacter/Definition/CharacterFile.cpp) の Decode が形式を検査し、[CharacterValidation](../../../ToyKit/src/KitCharacter/Definition/CharacterValidation.h) が生成・保存・読込で同じ範囲を検査する。UsesMotion が必要なモーションを判定する。編集は Gear のゲーム内パネルとは別の [Studio CharacterDesigner](../../../ToyKitGear/Apps/CharacterDesigner) が担当し、SaveCharacter を使う。

| 定義の項目と初期値 | 現行 JSON の表現・省略 | Designer の操作と制約 |
|---|---|---|
| turnSpeedDegPerSec は 720 | NPC、Enemy、Companion で必須。Player と None では指定不可 | Turn speed は度／秒。0 なら即時旋回 |
| id、name、model は空、role は None、stateGraph は空 | version 14、id、name、model、role が必須。stateGraph は任意 | 作品内 ID、モデル、役割、行動を設定。行動グラフは別定義 |
| markers は空、footstepSound は空、footstepVolume は 1、enableGroundPose は false | markers は任意。各 id、position は必須。足音と接地の 3 キーは必須 | MarkerPanel、AppearancePanel。マーカーの重複、音量を検査 |
| scale は 1、yaw は 180、body の offset は原点、scale は各 1 | 各項目と body 全体を省略可。指定する配列は 3 要素 | モデル倍率、向き、当たり判定。モデル倍率は 0.1〜6 |
| vision.fov は 60 度、vision.distance は 15、vision.nearDistance は 4、vision.requireLOS は false | vision 全体と各項目を省略可。CharacterCreateInfo も同じ既定値 | 視野・距離・遮蔽判定を設定 |
| appearance の font、candidateTexture、lockedTexture、rootBone は空、fitToGroundPlane は true、toon は false、contour は 1 | appearance 全体と各項目を省略可 | 外見と接地。空パスは表示なし |
| appearance.lights は空 | CharacterLightDesc の配列。空なら保存時に省略。各要素に light が必須、bone は省略可 | Appearance → Lights で取り付け先を選択。ライト名は空文字と重複を禁止 |
| fontSize は 40、nameColor は赤、nameHeight は 4、useSceneNameBoard と showHpOnNameBoard は true、nameMaxDistance と nameFadeDistance は 0 | 各項目を省略可。保存時は 0、false を含めて出力 | Show HP は戦闘の有無に依存せず、作品が HP を返すときだけ表示する |
| combat は未指定、parameters は空 | combat の欠落は **戦闘なし**。空のオブジェクトは標準の攻撃判定とノックバック。attack、knockback、hitParameters はそれぞれ省略可 | CombatRequirementFor を共有。None と NPC は不可、Player は任意、Enemy と Companion は必須 |
| motions は MotionDesc、player.motions は PlayerMotionDesc | 使用中の共通項目は必須。未使用でも初期値と異なる値は保存。操作用の 7 項目は個別に省略可。明示 0 を保持し、上書きがなければ player.motions を省略 | ResolvePlayerMotions() を共有。Default で項目ごとに共通設定に戻す |
| player と lockOn は未指定。breakDistance は 35、lostGraceSec は 0.7、orbitWallCollision は true、followWallCollision は false | Player だけが player を指定可能。lockOn.enabled の省略時は combat の有無に追従し、距離と猶予は個別に指定可能 | Default / On / Off を選択。Reset player settings は操作設定全体を解除する |

## 作品側のステータス管理

- [Character](../../../ToyKit/src/KitCharacter/Character.cpp) は近接、[Projectile](../../../ToyKit/src/KitProjectile/Projectile.cpp)、直接通知のいずれでも命中パラメーターを受信処理に渡す。未登録なら HP の減算は行わない。
- [OniTaiji の状態規則](../../../ToyKit/include/KitCharacter/Combat/Health.h) が個体の maxHp から hp を初期化し、damage を解釈する。[キャラクター定義](../../../Game/OniTaiji/KitGear/Characters) の最大 HP / 近接攻撃力は Momotaro と Ninja が 100 / 10、Orc が 50 / 15、Bunny、Cactoro、Dino が 30 / 10。Ninja は撃破後も退場しない。Master と Noriko は非戦闘。
- Designer の外見表示は初期状態、Play と本編は現在の状態を参照する。HP がなければ HP 表示を省く。敵・仲間の healthRatio は C++ ではキーなし、Lua では nil になる。
- [StarRelay](../../../Game/StarRelay/Scenes/RunScene.cpp) のトゲは残り時間を 3 秒減らす。HP による生死判定は不要。
- CharacterDesignerTests で作品、テンプレート、テスト用の計 12 件を読み書きし、マーカー座標の float 精度を考慮して全項目を比較する。

## 現行動作を確認するテスト

- [CharacterRoleRequirements](../../../tests/ToyKit/CharacterTests.cpp) で 5 役の戦闘あり・なしを比較する。None は非戦闘の編集用定義。C++ と JSON の両方で未指定なら攻撃判定なし。

- [CheckLayoutRoutes](../../../tests/Gear/LayoutTests.cpp) で地形、背景、マーカー経路、プレイヤー、NPC 巡回、スポナーの不正値を比較する。C++ 定義を拒否した場合、既存の Layout.json は適用しない。

- [LayoutTests](../../../tests/Gear/LayoutTests.cpp) で通常平面、海の省略、海の明示指定を比較。C++ と JSON の解決値、Gear 保存後に種別を変更したときの追従を確認する。
- [EnvironmentTests](../../../tests/Studio/EnvironmentTests.cpp) で空と照明指定の全 9 通り、天候による霧の補正、BGM のモード別の最小指定、音量 0 の保持、保存・別名保存・再読込と失敗時の設定保持を確認する。
- [HudEditorTests](../../../tests/Gear/HudEditorTests.cpp) で widget の有無、透明度 0、空文字、固定 pivot、画像参照と会話枠の既定値への復帰を確認する。
- [CharacterDesignerTests](../../../tests/Studio/CharacterDesignerTests.cpp) で C++ 初期値、非戦闘 NPC の保存・再読込、非戦闘 Player の個体値の一致を確認する。
- [CharacterWorkflow](../../../tests/Smoke/CharacterWorkflow.cpp) で C++ 直接指定、JSON 変換、Designer のファイル編集・再読込を比較する。Player のカメラ壁判定は両方とも既定値を反転して保存漏れを検出する。

- [ProjectSceneRoundTrips](../../../tests/Studio/EnvironmentTests.cpp) で OniTaiji、CoolClock、Starter の配置・環境・音声・HUD を再変換し、配置は Gear の下書きから復元した定義も比較する。

## Phase 5 の編集経路で維持する規則

- LayoutDraft は SceneLayoutDesc を一つ編集する。行の ID、初期値、実行時の対象への対応は保存しない。Editing().Layout() の desc は接地前の原値、GetSceneLayoutDesc は実行時の座標を保持する。
- 固定光源は EnvironmentDesc から実体に反映し、ゲーム中の時刻・動的光源・試聴状態は保存しない。シーン編集を閉じると未保存分を破棄する。
- HUD は `HudLayoutDesc::Validate()` を通った下書きだけを表示する。キャラクターの変更と競合は CharacterDesc を比較し、個体の実行状態は含めない。

- HUD の nineSlice はブロックの有無に意味がある。未指定は無効、border だけを指定すると有効。固定の既定値を省く処理でこの区別を失わない。
