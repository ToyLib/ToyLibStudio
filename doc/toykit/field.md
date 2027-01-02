# ToyKitでフィールドを作り、ステージを進める

[ToyKit でゲームを作る](README.md)

[ToyKit API リファレンス](../reference/toykit/README.md)

`ToyKit.h` をインクルードし、`toy::kit::IScene` を継承します。シーンを `GameFlow` に渡すと、環境、地形、キャラクター、UIの順に構築されます。アプリへの組み込みと結果画面の作り方は [Signal Tap の制作手順](README.md) を参照してください。

| シーンの関数 | ここで設定するもの |
|---|---|
| `DefineEnvironment()` | 空、初期天候、時刻など |
| `DefineWorld()` | 地面、移動範囲、静的オブジェクト、エフェクト |
| `SpawnCharacters()` | プレイヤーの生成と `SetPlayer` による登録 |
| `DefineUI()` | HUD、操作説明、目標などの画面表示 |
| `ProcessInput()` / `Update()` | 独自入力、クリア・敗北の判定 |

まず空と地面を置き、次に移動範囲とオブジェクトを設定します。キャラクターを配置したら、操作とAIをつなぎ、ステージの終了条件から次のシーンを選びます。

## 同じルールのステージを増やす

鬼退治の[草原](../../Game/OniTaiji/KitGear/Scenes/Field/Layout.json)と[雪原](../../Game/OniTaiji/KitGear/Scenes/Snow/Layout.json)は、[GameApp.cpp](../../Game/OniTaiji/src/GameApp.cpp) で別の ID を渡して同じ [FieldScene](../../Game/OniTaiji/src/Field/FieldScene.cpp) を生成します。各 ID に対応する配置、HUD、環境と遷移先が読み込まれます。同じ戦闘ルールのステージを増やす場合は、Gear でシーンデータを作成し、GameFlow にその ID のノードを追加してゲームを再起動します。C++ の登録リストを変更する必要はありません。

鬼退治の [FieldMenu](../../Game/OniTaiji/src/Field/FieldMenu.cpp) は道具と魔法の選択、[FieldObjective](../../Game/OniTaiji/src/Field/FieldObjective.cpp) は進捗の表示と配置失敗時の処理、[GuardianBattle](../../Game/OniTaiji/src/Field/GuardianBattle.cpp) は中ボス戦と仲間の加入を担当します。
[MountainScene](../../Game/OniTaiji/src/Field/MountainScene.cpp) はかがり火と峠での再集合、[OnigashimaScene](../../Game/OniTaiji/src/Field/OnigashimaScene.cpp) は鬼門・再挑戦・最終戦を扱うため、GameApp で個別に登録します。[VillageScene](../../Game/OniTaiji/src/Village/VillageScene.cpp) も個別に登録し、FieldScene の目標表示条件を共用しながら、祖父母の会話目標の検証と村の案内文を担当します。

レイアウトのステージ設定を保存し、シーンを再起動すると次の設定が反映されます。

| Layout.json の項目 | 動作 | 省略時 |
|---|---|---|
| `capturePresets` | プロジェクト、ToyKit の順にプリセットを探し、配置前に登録。実際の配置は別途指定 | 追加登録なし |
| `boundaryColor` | 手動指定または地形から計算したプレイ範囲の境界を RGB 各 0〜1 で表示 | 境界を自動生成しない |
| `allowPause` | 標準ポーズメニューを許可 | 許可 |
| `dialogueStyle` | `DialogueBox` の文字サイズ `fontSize` と選択肢の幅 `choiceWidth` を指定 | 24 px、幅 300 |
| `debugDraw` | ゲーム側で参照するフラグ。鬼退治では原点の基準線とプレイヤーのセンサーを表示 | 無効 |

鬼退治ではプレイヤーを `player.type` で選びます。FieldScene は戦闘可能なキャラクターを要求します。生成失敗時の遷移先は [GameFlow](../../Game/OniTaiji/KitGear/GameFlow.json) の `OniTaiji.PlayerSpawnFailed` で指定します。

## 敵の難易度を設定する

C++ では `DefineWorld()` で `SetSpawnDifficulty({.spawnPointRatio = 0.5, .respawnTimeScale = 1.5f});` と指定できます。指定したシーンでは難易度ファイルを読みません。未指定でスポーナーがある場合は、配置の確定後、`OnLayoutLoaded()` の前に選択中のプリセットを取得します。ファイルがない場合や不正な場合は標準倍率を使います。どちらも `SpawnDifficultyDesc` で同じ検証と補正を行います。

ステージタブの「敵の難易度」で使用するプリセットを選び、「難易度を保存」を押してシーンを再起動します。設定は全ステージ共通の [KitGear/Difficulty.json](../../Game/OniTaiji/KitGear/Difficulty.json) に保存されます。新しい ID でプリセットを追加すると選択中の値を引き継ぎます。

- 出現地点の使用率（`spawnPointRatio`）は 0〜1 です。スポーナーごとに地点数に掛け、端数を切り上げて先頭から使います。0 にすると敵が出現せず、鬼退治の雪原では 10 体撃破の条件を満たせません。
- 再出現時間の倍率（`respawnTimeScale`）には正の数を指定します。地点別の待ち時間があればその値に、なければグループの待ち時間に一度だけ掛かります。
- 設定ファイルがない場合や検証に失敗した場合は、元の配置と待ち時間を使います。ToyKit は配置のコピーに一度だけ補正を適用してから、標準または独自の生成関数に渡します。

## 1. 空と地面を置く

このガイドでは、原点から出発して 30 秒以内にゴールへ向かうステージを作ります。以下はシーンに追加するコードの抜粋です。`KitGear/Terrain/ground.glb` などは仮の素材名です。自分のゲームのアセットパスを設定し、地面、障害物、パーティクルの各ファイル名を手元の素材に合わせてください。

```cpp
#include "ToyKit.h"

class MeadowScene final : public toy::kit::IScene
{
public:
    MeadowScene() : IScene("Meadow") {}
protected:
    void DefineWorld() override
    {
        if (GetEnvironment()) return;
        auto& env = EnsureEnvironment();
        auto& settings = env.Settings();
        settings.time.hour = 10;
        settings.time.minute = 0;
        settings.time.running = false;
        settings.sky = toy::SkyMode::Weather;
        settings.lighting.automatic = true;
        settings.weather.overlay = true;
        settings.weather.type = toy::WeatherType::CLEAR;
        env.Apply(true);
    }

    void OnLayoutLoaded() override
    {
        CreatePlayAreaBoundary(Vector3(1.0f, 0.84f, 0.46f));
    }
};
```

この例では `DefineWorld()` で読み込み済みの環境を確認し、ファイルがないときだけ初期値を設定します。`EnsureEnvironment()` でシーン開始時の設定を控えます。終了時に空や照明を復元できます。雪なら `toy::WeatherType::SNOW` を指定します。時刻と時間の進み方は `TimeOfDaySystem` で設定します。

<a id="ground"></a>
### Stage で背景画像を設定する

**F10 → Stage → Background 2D** の **Texture** で、ゲームの `Assets/`、`KitGear/Textures/`、`ToyKit/Textures/` から画像を選びます。選択すると **Enabled** がオンになり、その場で確認できます。オフにしても画像の指定は残ります。

**Fit** は中央を基準に、**Cover** で画面を埋め、**Contain** で画像全体を収めます。どちらも縦横比を保ちます。**Stretch** は画面の幅と高さに合わせて伸縮します。空は背景の後に描かれるため、画像を覆う場合は **Environment → Sky** を確認してください。背景の設定は空や天候を変更しません。

**Save and restart** で地形や配置と一緒に `Layout.json` に保存します。例えば次の設定でゲームの `Assets/forest.jpg` を表示します。

```json
{
  "background2D": {"enabled": true, "texture": "forest.jpg", "fit": "Cover"}
}
```

### Stage で地形を登録する

1. 移動できる地面を `KitGear/Terrain/` に置きます。**F10 → Stage → Ground → + Add → Mesh** を開くと、このフォルダ以下の GLB、glTF が並びます。外部テクスチャなどはモデルからの相対位置を保ちます。
2. **Position** はワールド座標、**Rotation (deg)** は XYZ 軸の回転角、**Scale** は各軸の正の倍率です。**Walkable** をオンにしたメッシュのポリゴンをまとめて地形として登録します。
3. **Play Area** を **Auto** にした地形全体の XZ 外接矩形から各辺を 1 単位内側に寄せます。余白は X、Z それぞれの幅の 10% が上限です。手動指定の範囲と地形の当たり判定は変わりません。離れた地面の間も矩形に含まれます。見えるだけの遠景は Walkable をオフ、Play Area を **Off** にします。
4. 一覧で行を選ぶと、その地形だけの設定が下に表示されます。**Duplicate** は同じアセットを参照する配置を複製します。**Remove** は選択した配置だけを取り除きます。**Save and restart** で地形を作り直します。編集中の描画、当たり判定、Ground Snap は再起動前の地形を使います。

`KitGear/Scenes/Meadow/Layout.json` の例です。`ground` は 1 件でも配列で指定します。省略した位置と回転はゼロ、倍率は 1、Walkable はオン、Play Area は Off です。JSON で Off を明示する場合は `"playArea": "None"` を指定します。

```json
{
  "ground": [
    { "model": "Definitions/Terrain/ground.glb", "playArea": "Auto" },
    { "model": "Definitions/Terrain/hills.glb", "position": [0, 0, 80],
      "rotation": [0, 45, 0], "scale": [2, 1, 2],
      "collision": false, "playArea": "None" }
  ]
}
```

OniTaiji の [Field](../../Game/OniTaiji/KitGear/Scenes/Field/Layout.json) と [Snow](../../Game/OniTaiji/KitGear/Scenes/Snow/Layout.json) はシーンごとに別の地形を指定しています。境界線を描く場合は、地形の読み込み後に呼ばれる `OnLayoutLoaded()` で `CreatePlayAreaBoundary` を呼びます。

### Terrain Designer でテクスチャから地形を作る

1. ランチャーから **Terrain Designer** を開き、**Game** で KitGear を導入したプロジェクトを選びます。
2. **New Terrain...** で名前、X/Z のサイズ、解像度、テクスチャを指定し、**Create** を押します。名前は半角英字で始め、英数字とアンダースコアを使います。テクスチャ候補の先頭には `Definitions/Terrain/Textures/` と `ToyKit/Terrain/Textures/` の地形用素材が並びます。通常の `KitGear/Textures/` と `ToyKit/Textures/` も選べます。
3. **Material** で色、UV の繰り返し回数、光沢を調整します。サイズ・解像度を変更するときは **Resize...** で高さを再サンプリングします。ブラシの履歴は消え、解像度を下げると細部が失われます。
4. 上面図をドラッグして起伏を付けます。**+ Raise** は盛り上げ、**- Lower** は掘り下げです。Shift を押している間は方向が反転します。**Smooth** は段差を緩め、**Flatten** は指定した高さに近づけ、**Restore** は編集開始時の形に戻します。ホイールで半径、**Strength** で強さ、**Falloff** で中心からの減衰を調整します。**Undo / Redo** は最大 32 操作です。
5. 3D ビューはドラッグで回転、ホイールで拡大縮小、**Fit** で視点を戻します。**Wire grid** と **Slope** は地形を間引いた確認用の格子です。**Sea level** は高さの目安を示す青い格子で、海面の設定は Stage で行います。
6. **Save** で `KitGear/Terrain/Field.terrain.json` と `Field.height` を保存します。この 2 ファイルを対で管理してください。テクスチャは参照先に残します。GLB は不要です。

サイズは X と Z で個別指定でき、解像度は 33、65、129、257 の各軸同数です。上面図の表示は最大 129 × 129 に間引きます。ブラシ、3D 描画、接地判定には指定した解像度を使います。高さファイルは +Z 側の行から X 昇順に並べたリトルエンディアンの float32 です。

### Stage で選択して微調整する

**F10 → Stage → Ground → + Add → Terrain** でアセットを選び、位置、回転、倍率、Walkable、Play Area を指定します。既存の地形を置き換える場合は、元の Ground を外してから保存します。

```json
{
  "ground": [
    { "terrain": "Definitions/Terrain/Field.terrain.json", "collision": true, "playArea": "Auto" }
  ]
}
```

**Quick Edit...** で高さだけを調整できます。**Save...** は確認後に共有アセットを上書きします。ほかのシーンに影響させたくない場合は **Save As** で別名保存します。選択中の Ground の下書きだけが新しいアセットを参照します。保存後に **Save and restart** で描画・接地判定・海岸の高さマップを更新します。Stage の Discard changes では、保存済みのアセットは戻りません。

### GLB の起伏を調整する

Ground 一覧で GLB を選択し、**Terrain Edit...** でモデルの上面図を開きます。明るい部分ほど高く、半径と高さは Ground の回転・倍率を適用する前の値です。付属の Snow、Field のように、変換のない単一ノードに三角形メッシュが一つあり、位置と法線が独立した float 配列で、画像を内蔵した GLB が対象です。

- **Raise / Lower** で **+ Raise**（盛り上げ）か **− Lower**（掘り下げ）を選び、左ドラッグします。Shift を押している間だけ方向が反転します。ブラシの水色の＋は盛り上げ、オレンジの−は掘り下げを示します。ホイールで半径を変えます。
- **Smooth** は隣の頂点との段差を緩め、**Flatten** は指定した Local Y に近づけます。
- **Restore** はブラシ内、**Reset All** は全体を開いた時の高さに戻します。**Undo** または Cmd / Ctrl + Z で最大 32 操作を戻せます。Esc で保存せずに閉じます。

**Save As** で新しい GLB を Terrain フォルダに書き出し、選択した Ground の下書きに割り当てます。続けて **Save and restart** でシーンの参照を保存し、描画と接地判定を更新します。

作成した GLB を再編集すると **Overwrite GLB** も選べます。上書きは同じファイルを使う全シーンに影響します。GLB の保存は即時で、Stage の Discard changes ではファイルを元に戻せません。開いてから外部で変更された場合は別名で保存してください。

### 水平な地形を追加する

**F10 → Stage → Ground → + Add → Plane** でモデルファイルなしの正方形を追加できます。追加時は原点を中心とする一辺 2000 の平面で、Walkable は Default (On)、Play Area は Default (Off) です。**Position X/Z** で中心の水平位置、**Height** で標高（ワールド Y）を指定します。Plane Size が一辺の長さ、Color が RGB です。地形用の平面はカメラに追従しません。回転と倍率は指定できません。

```json
{
  "ground": [
    { "model": "ToyKit/Terrain/Field.glb", "playArea": "Auto" },
    { "planeSize": 2000, "position": [0, -10, 0], "color": [0.35, 0.48, 0.25],
      "collision": true, "playArea": "None" }
  ]
}
```

この例では地形の外側でも高さ −10 で接地できます。平面は自動計算するプレイ範囲に含めません。水面のように足場にしない場合は `collision` を `false` にします。平面だけでステージを作る場合は `playArea` を `"Auto"` にします。

### 平面を海に切り替える

**Stage → Ground → + Add → Ocean** で海を追加します。既存の平面は一覧で選び、**Ocean** をオンにすると海に切り替えられます。**Save and restart** で反映します。**Position X/Z** が海面の中心の水平位置、**Height** が海面の標高、Deep Color が水の基本色です。Plane と Ocean はどちらも `position` に X、Y、Z の順で保存します。色、Walkable、Play Area、Camera Floor の明示設定は切り替えても残ります。**Default** に戻すと Walkable と Camera Floor は地形種別に従い、Play Area はどの地形でも Off になります。色は **Override Color** で上書きし、解除すると通常平面は白、海は深い青に戻ります。

```json
{ "planeSize": 2000, "ocean": true, "position": [0, -7, 0],
  "collision": false, "cameraFloor": true, "playArea": "None" }
```

**Camera Floor** は Ocean では既定でオン、通常の Plane ではオフです。オンにすると、平面の範囲内にある Orbit / Follow の視点を平面の高さ + 0.1 以上に保ちます。透視投影では、画面手前で水面が途切れないよう、近クリップ面の下端が平面より上に収まるまで視点を引き上げます。Walkable がオフでも有効で、キャラクターの接地や固定カメラには影響しません。海面下に視点を移したい場合は **Off**（`"cameraFloor": false`）を選び、**Save and restart** で反映します。

配置済みの海は Stage を開くと一時停止中でも波が動き、色やスライダーの変更をその場で確認できます。別タブに移ると元の海に戻り、Stage に戻ると下書きを再表示します。**Save and restart** で保存し、**Discard changes** で Stage と Layout の編集をまとめて破棄します。海の新規追加、位置、サイズ、接地判定は再起動後に反映されます。

| Stage | Layout.json | 初期値 | 効果 |
|---|---|---|---|
| Deep Color | `color` | [0.015, 0.12, 0.26] | 水の基本色 |
| Shallow Color | `shallowColor` | [0.035, 0.48, 0.52] | 浅瀬の色。Depth Color がオフのときは視線と波の傾きに応じて混ぜる色 |
| Wave Strength | `waveStrength` | 0.22 | 波の傾き。0 で平らになる |
| Wave Speed | `waveSpeed` | 1 | 動く速さ。0 で停止 |
| Wave Scale | `waveScale` | 1 | 大きいほど波の間隔が狭くなる |
| Wind Angle (deg) | `windAngle` | 0 | 波の進む向き。0° は +X、90° は +Z、−90° は −Z |
| Reflection | `reflectionStrength` | 0.75 | 空の反射の強さ（0〜1） |
| Sun Glitter | `sunGlitterStrength` | 1 | 太陽光のきらめきの強さ |
| Depth Color | `depthColor` | false | 地形と海面の高さの差で浅瀬と沖を色分け |
| Depth Range | `depthRange` | 4 | Deep Color に達する水深 |
| Shore Foam | `foamEnabled` | false | 岸に沿って白波を描画 |
| Foam Width | `foamWidth` | 0.5 | 白波が届く水深。緩い斜面ほど水平に広がる |
| Foam Strength | `foamStrength` | 0.85 | 泡の濃さ（0〜1） |
| Foam Speed | `foamSpeed` | 0.8 | 白波の速度。0 で泡の動きだけを停止 |
| Foam Color | `foamColor` | [0.9, 0.98, 1] | 泡の色 |

Depth Color と Shore Foam は同じシーンの Ground に地形モデルがあるときに使えます。地形モデルを変更したときは保存して再起動すると高さマップが更新されます。OniTaiji の Field では Depth Range を 2.4、Foam Width を 0.45 に設定しています。

海の JSON で `collision` と `playArea` を省略すると、どちらもオフになります。OniTaiji の Field は海面の Walkable をオフにし、海岸に向かって低くなる `ToyKit/Terrain/Field.glb` で接地を判定します。波と反射の調整方法は [OceanComponent](../reference/toylib/07-environment.md#海) を参照してください。

### コードから地形を作る場合

`GroundDesc` の `collision`、`autoPlayArea`、`planeColor`、`cameraFloor` は省略できます。実際の値はそれぞれ `ResolveCollision()`、`ResolveAutoPlayArea()`、`ResolvePlaneColor()`、`ResolveCameraFloor()` で取得します。`if (ground.collision)` は指定の有無を調べるため、明示した false でも成立します。衝突が有効かどうかは `if (ground.ResolveCollision())` で判定してください。

固定の平面には `GroundDesc::planeSize` を指定します。`cameraFloor` はこの平面専用です。`model` や `terrain` の地形では `false` でも指定できません。複数の地形をまとめて登録する場合は Layout の `ground` 配列を使います。

```cpp
toy::kit::GroundDesc floor;
floor.planeSize = 100.f;
floor.autoPlayArea = true;
floor.position = Vector3(0, -2, 0);
floor.planeColor = Vector3(.35f, .48f, .25f);
floor.cameraFloor = true;  // 通常の平面でも視点を平面より上に保つ
SetPlayArea(GetStage().PlaceGround(floor, {}));
```

`GetStage().PlaceGround(desc, terrains)` の第2引数には、平面やモデルの場合は空のマップ、`desc.terrain` を使う場合はその論理パスをキーとする解決済みの `SceneTerrains` を渡します。指定した地形がマップにない場合は例外になります。ファイルから定義を読み込む場合は Layout の `ground` に指定してください。

同じ地面を二重に生成しないよう、コードで地形を置くシーンでは Layout の `ground` を省きます。`PlaceGround()` は地面メッシュを表示し、そのポリゴンを物理ワールドの地形として登録します。`GroundDesc` の `position`、`rotation`、`scale` も指定できます。`autoPlayArea` が true の場合は余白を取った移動範囲を返し、未指定または false の場合は `std::nullopt` を返します。メッシュを読み込めない場合やポリゴンが空の場合は `std::nullopt` を返します。登録した地形はシーン終了時に解除されます。

### 基本図形で目印を置く

`DefineWorld()` で球や立方体を置けます。図形は表示専用で、地形、当たり判定、移動範囲には影響しません。戻り値の `Actor*` はシーンが管理し、終了時に破棄します。寸法が不正な場合や描画環境がない場合は `nullptr` が返ります。

```cpp
using namespace toy::kit;
AddSphere(Vector3{0, 1, 0}, 1.f, Vector3{0.2f, 0.65f, 1.f});
AddCube(Vector3{3, 0.5f, 0}, 1.f, Vector3{1.f, 0.8f, 0.2f});
PlacePrimitive({.shape = primitive::Grid{12, 8, 12, 8},
                .color = Vector3{0.4f, 0.5f, 0.6f}}, Vector3{0, 0.01f, 0});
```

複数の場所で使う図形や判定付きの図形は [Object Designer](designers/object.md) で保存し、Layout の **+ Static** から配置します。形状と色は `KitGear/Objects/StepBlock.json` の `primitive` に保存します。`Layout.json` には次のように ID と配置を記録します。

```json
{
  "staticObjects": [
    {"type":"Object/StepBlock", "position":[0,0,0]},
    {"type":"Object/StepBlock", "position":[3,0,0], "scale":1.5}
  ]
}
```

以下はオブジェクト定義の `primitive` に指定できる形状と寸法です。

| shape | 寸法 |
|---|---|
| Box | `size` に XYZ の長さを配列で指定。3 辺をそろえると立方体 |
| Sphere | `radius` |
| Plane | `width`、`depth` |
| Cylinder、Cone、Capsule | `radius`、`height`。Capsule の全高は直径以上 |
| Ring | `innerRadius`、`outerRadius`。内半径を 0 にすると円盤 |
| Grid | `width`、`depth`、`xDivisions`、`zDivisions`。分割数は各 1〜512 |

`mode` は `Lit`（既定）、`Unlit`、`Wire` から選べます。Grid は常に線で表示します。影の有無はオブジェクト定義の `shadow`、全体の倍率は `scale` で指定します。

## 2. 移動範囲と境界表示を設定する

**F10 → Stage → Custom bounds** で **Min X/Z** と **Max X/Z** を指定できます。各軸で Min が Max より小さくなるようにします。**Layout → Top View** で下書きの枠を確認し、**Save and restart** で移動制限と境界表示に反映します。C++ で範囲を設定する例は [Star Relay の MakeRunLayout](../../Game/StarRelay/Scenes/RunScene.cpp) です。

```json
{
  "playArea": { "min": [-16, -9], "max": [16, 9] }
}
```

Custom bounds を外すと、各地形の **Play Area** が **Auto** のものから範囲を計算します。地形自体の変更は再起動後に反映されます。

コードで地面を置く場合は `PlaceGround()` の戻り値を `SetPlayArea()` に渡します。地面を遠景まで描きたい場合は、地面を配置してから遊べる範囲を手動で指定します。

```cpp
GetStage().PlaceGround({.model = "Definitions/Terrain/ground.glb"}, {});
SetPlayArea(toy::kit::PlayArea{
    .min = Vector3(-80.0f, 0.0f, -60.0f),
    .max = Vector3( 80.0f, 0.0f,  60.0f),
});
CreatePlayAreaBoundary(Vector3(1.0f, 0.84f, 0.46f));
```

- `SpawnCharacters()` で、制限するキャラクターのPrefabに `ConstrainToPlayArea(body)` を呼びます。Agentを使っている場合は `GetBody()` でPrefabを渡します。制限は呼び出し時の範囲を使い、キャラクターの中心をワールド座標のXZ矩形内に収めます。高さ方向はジャンプや地形に従います。
- 点線を出す場合は、地面と範囲を設定した後に `CreatePlayAreaBoundary(color)` を呼びます。`Update()` で `UpdatePlayAreaBoundary(body.GetPosition())` を呼ぶと、プレイヤーに近い区間がフェードインします。点線のジオメトリは地形に沿って生成されます。

### 地形と配置物の上面を使い分ける

- `SnapToTerrain(p, offset)` は地形の高さに offset を加えて p の Y に反映します。地形がない場合は座標を維持して false を返します。Layout の **Ground Snap** も同じ地形を参照します。
- `TerrainPoint(x, z, offset)` は地形からの高さを指定して座標を作ります。地形がない場合は Y が offset になります。
- `SnapToTop(p)` は地形と Ground 属性を持つ配置物の最上面を使います。Layout の **Place on top** が使う処理です。

### 固定カメラ

`SpawnCharacters()` で視点と注視点のマーカー ID を指定します。どちらかがない場合や二点が重なる場合は false が返るので、座標で既定位置を指定できます。

```cpp
const auto center = TerrainPoint(0, 0);
if (!UseFixedCamera("CameraEye", "CameraTarget"))
    UseFixedCamera(center + Vector3(0, 26, -19), center);
```

同じシーン内の再指定では固定カメラを再利用します。標準プレイヤーの初回更新やロック状態の変更でも固定視点を維持します。

## 3. 静的オブジェクトとエフェクトを置く

### 静的オブジェクト

岩や建物などは、`StaticObjectPlacement` にモデルと座標を指定して `MakeStaticObject()` で生成します。必要に応じて `rotation`、`actorScale`、`colliderFlags` などを指定します。複数をまとめて作る場合は、配置データのリストを `MakeStaticObjects()` に渡します。

```cpp
// シーンのメンバー
std::vector<std::unique_ptr<toy::kit::StaticObject>> mStaticObjects;

// DefineWorld() の中
mStaticObjects.push_back(toy::kit::MakeStaticObject(GetApp(), {
    .desc = {
        .model = "Definitions/Objects/brick.glb",
        .actorScale = 1.0f,
        .colliderFlags = toy::C_GROUND | toy::C_WALL,
    },
    .position = Vector3(10.0f, 0.0f, 20.0f),
}));
```

生成したPrefabはシーンのメンバーなどで所有します。`unique_ptr` を破棄すると、対応するActorの破棄が予約されます。

### エフェクト

[Particle Designer](designers/particle.md) で作った演出は、物に付けるときは Object Designer の **Particles**、独立した地点に置くときは **Layout → + Particle**、カメラに追従させるときは **Environment → Particles** で選びます。OniTaiji では焚き火の Fire、水辺の WaterSplash、雪原の Snow がそれぞれの例です。

C++ からは [KitWorld/Object](../reference/toykit/06-kit-object.md) の `EffectActorDesc` に `particle` と `light` を指定します。付属光のある粒子に対して `light` を明示すると、指定した1灯が優先されます。

```cpp
const toy::kit::EffectActorDesc flame{
    .particle = toy::kit::LoadParticle(toy::kit::DefinitionPaths(*GetApp()->GetAssetManager()), "Fire"),
    .light = toy::kit::LocalLightDesc{
        .color = Vector3(1.0f, 0.5f, 0.0f),
    },
};
```

`DefineWorld()` では、用途に合わせて配置方法を選びます。

```cpp
// 単独配置。第2引数はワールド座標。
CreateActor<toy::kit::EffectActor>(flame, Vector3(-8.0f, 0.0f, -30.0f));

// 静的オブジェクトに取り付ける。base は所有している StaticObject の参照。
CreateActor<toy::kit::EffectActor>(flame, base, Vector3::Zero);
```

取り付け時の第3引数は親のローカル座標です。`Vector3::Zero` なら親の原点に配置され、親が重力で落ち着くとエフェクトも追従します。親が破棄されると取り付けたエフェクトも終了します。`CreateActor()` で生成したエフェクトはシーン終了時にも破棄されます。

## 4. キャラクターを配置して操作とAIをつなぐ

`SpawnCharacters()` で `mPlayer = SetPlayer(std::move(agent));` とすると、シーンが Agent を所有します。戻り値は本体へのポインターです。生成失敗時と二重登録時は nullptr です。登録したプレイヤーは `Update()` の直前に一度更新されます。ゲーム側で所有と入力・更新を続ける場合は `SetCharacterPlayer(agent->GetBody())` で参照だけを渡します。[生成例](character-workflow.md)

### マーカーから地点と経路を取得する

F10 → Layout で設定したマーカーは `OnLayoutLoaded()` から参照できます。次の例の `CreateStar` と `CreateSpike` はゲーム側の生成関数です。

```cpp
void OnLayoutLoaded() override
{
    for (const auto& marker : Markers().Group("Stars"))
        CreateStar(marker.position);

    for (const auto& route : Markers().Routes("Spikes"))
        CreateSpike(route.start, route.end, route.period, route.phase);
}
```

- `Markers().Find("Gate")` は ID で 1 件を検索します。`FindMarker("Gate")` と同じく、見つからないときは `nullptr` を返します。
- `Group(name)` はグループ名が完全一致する地点を Layout の配列順で列挙します。空の名前では何も返しません。ビューと地点への参照はシーンの再読み込みをまたいで保持しないでください。
- `Destination(marker)` は `route.to` の参照先を返します。経路の省略、自己参照、参照先の欠落では `nullptr` になります。
- `Routes(name)` は該当グループを始点とする解決済み経路を配列順に値で返します。終点は別グループやグループ未指定でも使えます。`period` は秒、`phase` は度です。経路を持たない地点は除外されます。自己参照や存在しない終点は Layout 読み込み・保存時にエラーになります。

検証時も `SceneLayoutDesc::Markers()` で同じ検索ができます。[NPC の巡回](../development/roadmap/scene-markers.md#npc-のグループ巡回) ではグループの配置順で目的地を選び、移動側が到着を知らせるまで次に進みません。`route` は不要です。

### 話しかける、調べる

Layout に配置する NPC は `DefineWorld()` または `SpawnCharacters()` で型名と操作を登録します。同じ型が複数あれば、それぞれが操作対象になります。

```cpp
RegisterNPCInteraction("Guide", {
    .radius = 3.5f,
    .prompt = "村へ移動する",
    .available = [this] { return mPlayer && mPlayer->IsMovable() && mPlayer->IsGrounded(); },
    .onInteract = [this] { RequestChange("Village"); }
});
```

会話を始める場合は [Scene Slot の例](../reference/toykit/07-kit-scenario.md#配置したnpcに話しかける) を参照してください。手動で生成した対象には `RegisterInteraction(guide, ...)` で Prefab の参照を渡せます。

HUD Designer の **標準HUDを追加** で `InteractionHint` を配置します。会話には `DialogueBox` も追加します。

ヒントと決定入力は、半径内で操作できる最寄りの対象を選びます。同距離なら登録順です。撃破済み、退場中、破棄済みの対象は除外します。`available` は表示時と入力時に呼ばれるため、判定だけを行います。一度だけ使える宝箱などは `EventTriggerComponent::CanFire()` と `Fire()` を組み合わせられます。[草原の HUD](../../Game/OniTaiji/KitGear/HUDs/Field.json)

標準の `IScene::ProcessInput` では Confirm で操作を実行したフレームの入力をプレイヤーに渡しません。独自の `ProcessInput` を実装する場合、標準入力を通す箇所で `IScene::ProcessInput(input)` を呼びます。決定ボタンを変える場合は代わりに `ProcessPlayerInput(input, input.Pressed(toy::Button::North))` を呼びます。

## 5. ゴール到達と時間切れを判定する

原点から見て右に 10、前方に 20 の場所をゴールにします。地面の範囲に収まるように座標を調整し、目印に前節の炎を置きます。障害物と同じ位置になる場合は、障害物を別の場所へ移します。

```cpp
// シーンのメンバー
const Vector3 mGoal{10.0f, 0.0f, 20.0f};
float mSecondsLeft = 30.0f;
bool mFinished = false;

// DefineWorld() 内で flame を定義した後に追加
CreateActor<toy::kit::EffectActor>(flame, mGoal);
```

次の抜粋では、`SetPlayer` が返した本体を `mPlayer` に保持し、[入門編](README.md) の `signaltap::ResultScene` を使います。自作の結果画面を使う場合は遷移先を置き換えます。

```cpp
void Update(float dt) override
{
    if (mFinished || !mPlayer) return;
    const auto& pos = mPlayer->GetPosition();
    UpdatePlayAreaBoundary(pos);

    const float dx = pos.x - mGoal.x;
    const float dz = pos.z - mGoal.z;
    const bool reached = dx * dx + dz * dz <= 2.0f * 2.0f;
    mSecondsLeft -= dt;
    if (!reached && mSecondsLeft > 0.0f) return;

    mFinished = true;
    RequestChange(std::make_unique<signaltap::ResultScene>(reached));
}
```

高さを無視して半径 2 以内で成功とします。同じ更新で制限時間を超えた場合も到達を優先します。立ち止まって時間切れになる場合と、目印に入って成功する場合を試します。再挑戦時にフィールドへ戻すには、結果画面の `ProcessInput()` で生成するシーンを `PlayScene` から自作のフィールドに変更します。

## F10 でシーンの配置を編集する

NPC と敵を Designer から追加できるようにする手順は、[新しいゲームで最初のシーンを作る](character-workflow.md) にまとめています。

Scene Editor は ToyKit の標準機能です。開発者モードが有効なとき、`GameFlow::ProcessInput()` が **F10** で開閉します。ゲーム側でキーを判定する必要はありません。編集中も毎フレーム入力を渡してください。

```cpp
void ProcessInput(const toy::InputState& input) override
{
    mFlow->ProcessInput(input);
}
```

F10 でゲームが一時停止し、最初に **Layout** が開きます。タイトル画面を含む全シーンで 4 タブを切り替えられます。

| タブ | 編集するもの |
|---|---|
| **Stage** | 背景画像、ポストエフェクト、地形メッシュ、当たり判定、移動範囲 |
| **Layout** | プレイヤーの開始位置、静的オブジェクト、NPC、仲間、敵の出現地点、パーティクル、マーカー、NPC の巡回グループ |
| **Environment** | 時刻、天候、照明、霧 |
| **Audio** | シーン曲、音量、フェードイン、試聴 |
| **[HUD](../reference/toykit/08-kit-hud.md)** | ゲーム画面上の表示枠の移動・リサイズ。Save で個別に保存 |

タブの直下に **保存 → 別名で保存 → 再読込 → 変更を破棄** の操作バーがあります。編集欄をスクロールしても操作バーと保存先は表示されます。幅が狭い場合はボタンが2段に並びます。HUD の別名保存は無効です。使用する HUD の切り替えには編集欄の「HUD を割り当て」を使います。

**Stage と Layout は同じ下書きを使います。** どちらからも **Save and restart** でまとめて保存し、シーンを再起動できます。**Discard changes** も両方に作用します。再起動の前に Environment、Audio、HUD の変更を保存するか **Discard changes** で破棄してください。

**Discard changes** は保存時または初期の設定に戻し、**Reload** はファイルを読み直します。どちらも未保存の変更がある場合は確認画面が開きます。F10 で閉じると全タブの未保存分を破棄します。Environment では固定光源を編集できます。動的光源はゲームが更新し、エディターでは現在値を確認できます。

### 保存前にシーンを検査する

**F10 → Check** で現在のシーンを検査します。Stage・Layout・HUD に未保存の変更があれば下書きを使います。検査ではファイルの保存やシーンの再起動を行いません。結果はボタンを押した時点のものです。修正後にもう一度 **Check** を押してください。

- シーン初期化時と HUD 再読み込み時にも同じ検査を行い、問題を `[Scene]` ログに出します。配置や HUD の形式エラーがあると、該当ファイルの内容に依存する検査は行えません。
- 例として `HUDs/Run.json [Score] expected Text, got Gauge` は、HUD の Score が Gauge になっていてゲームが求める Text と一致しないことを示します。共有 HUD では割り当て先のファイルを確認します。
- 検査対象は配置・経路、登録済みの生成先、地形やキャラクター・配置物・パーティクル・HUD の直接参照素材、手動登録した HUD の型です。モデル内部の依存ファイルや実際に歩いて到達できるかは検査しません。

ゲーム固有の条件は `IScene::ValidateLayout` と `ValidateHud` に追加します。[Star Relay の例](../../Game/StarRelay/Scenes/SceneChecks.h) では `report.Report` で配置の不備を、`report.RequireWidget` で必要な HUD の ID・型・自動生成設定を検査します。テストからは初期化済みの `scene.CheckScene()` でメッセージ一覧を取得できます。

未保存の定義を検査する場合は `scene.CheckScene({.layout = &layout, .environment = &env, .audio = &audio, .hud = &hud})` のように `SceneCheckInput` に各 Desc のアドレスを指定します。指定した項目だけを検査中に差し替え、プレイ中のシーンや保存ファイルには反映しません。

### 鳥瞰で配置を確認する

**F10 → Layout → Top View** で真上からの平行投影に切り替えます。右が +X、上が +Z です。プレイ範囲と配置地点が画面に収まるように表示します。プレイ範囲がない場合は地形の原点と配置地点を基準にします。

- マーカーや白い点を左クリックすると、対応する配置が一覧で選択されます。重なった地点は一覧から選べます。
- 点を左ドラッグすると、配置を XZ 平面上で移動できます。手動の Y は維持され、**Place on top** が有効な配置は移動先の床に追従します。移動は下書きに反映され、**Save and restart** で保存できます。
- 画面内表示では **Tab** で操作パネルだけを隠せます。配置点や選択枠は残るので、パネルに隠れていた場所でも選択・ドラッグできます。もう一度 **Tab** を押すとパネルが戻ります。
- 右ドラッグで視点を移動し、ホイールで拡大縮小します。**Center Selected** で選択地点に移動し、**Fit All** で表示範囲を計算し直します。
- 水色の枠はプレイ範囲です。Custom bounds の編集中は有効な下書きの値を表示します。黄色の矢印は [NPC の巡回グループ](../development/roadmap/scene-markers.md#npc-のグループ巡回) の目的地の順序を示します。実際に歩けるかどうかはゲーム内で確認してください。

鳥瞰の設定は編集画面だけに適用されます。チェックを外すと通常の配置編集に戻り、編集を終了するとゲームのカメラに戻ります。

### シーン ID と保存先

登録時または直接生成時の `IScene` コンストラクタに英字で始まる ID（半角英数字とアンダースコア）を指定します。地形だけのシーンなら ID の指定だけで保存と自動読み込みができます。配置する種類がある場合は `DefineWorld()` で生成関数を登録します。

```cpp
MeadowScene() : IScene("Meadow") {}
```

| 設定 | ゲームの Assets からの相対パス | 読み込み |
|---|---|---|
| Audio | `KitGear/Scenes/Meadow/Audio.json` | `SetAudio()` を省略した場合に `DefineEnvironment()` の直後に読み込み |
| Environment | `KitGear/Scenes/Meadow/Environment.json` | `SetEnvironment()` を省略した場合に `DefineEnvironment()` の直後に読み込み |
| Stage・Layout | `KitGear/Scenes/Meadow/Layout.json` | `DefineWorld()` の直後、`SpawnCharacters()` の前に自動読み込み |

- **Save** はシーン ID から保存先を決めます。JSON がない場合、Environment は最初にエディタを開いた時点の設定、Layout は空の配置から始めます。保存すると次回から読み込まれます。既存ファイルの上書き前にはバックアップを作成します。
- **Save As...** は対象の JSON（Stage と Layout は共通）を別の ID に新規保存します。たとえば `MeadowNight` なら `KitGear/Scenes/MeadowNight/` に保存します。既存ファイルは上書きしません。元のシーン ID は変わりません。
- ID を指定しないシーンは `DefineEnvironment()` で `SetEnvironment(desc)` を呼びます。ファイルから読み込む場合は シーン ID を指定し、定義マウントのシーンディレクトリに `Environment.json` を配置します。
- 起動時に実行用の Assets コピーを参照している場合、再ビルド前に編集した JSON をソース側にも反映してください。

OniTaiji では **F9** で [Scene Selector](../reference/toykit/01-kit-core.md) を開き、移動後に **F10** で編集できます。[Scene Editor のタブ操作](../reference/toylib/12-engine-developer.md)も参照してください。

当たり判定を付ける場合は、ランチャーの [Object Designer](designers/object.md) でモデルと箱の大きさを調整して保存します。**F10 → Layout → Refresh Assets → + Static** で `Object/<ID>` を選びます。モデルだけを選んだ場合は定義の当たり判定や音を使いません。

表示だけの小物は `KitGear/Objects/` にモデルを置き、**Layout → + Static** から選択します。ファイルの論理パス（`Definitions/Objects/...`）が配置の `type` になります。起動中に追加したら **Refresh Assets** で更新します。自動登録したメッシュには当たり判定や演出は付きません。OniTaiji では [Object/Campfire](../../Game/OniTaiji/KitGear/Objects/Campfire.json) で炎と燃焼音を含む焚き火、[Object/Brick](../../Game/OniTaiji/KitGear/Objects/Brick.json) で上に乗れる煉瓦を配置できます。

この例では `Application_Settings.json` の `developerMode.enabled` を有効にします。`DefineWorld()` で配置する種類を登録します。以下は静的オブジェクトだけを扱う例です。第 3 節の `mStaticObjects` を使い、シーン名とファイル名を自作のものに合わせます。

```cpp
RegisterStaticObject("Brick", [this](const toy::kit::PlacementDesc& item) {
    mStaticObjects.push_back(toy::kit::MakeStaticObject(GetApp(), {
        .desc = {.model = "Definitions/Objects/brick.glb", .actorScale = item.scale.value_or(1.0f)},
        .position = item.position,
        .rotation = item.rotation,
    }));
});
```

- `RegisterNPC` は `const PlacementDesc&`、`RegisterEnemy` は `const SpawnerDesc&` を受け取る生成関数を登録します。名前は配置 JSON の `type` と一致させます。未登録の種類はログを出して生成をスキップします。
- 静的オブジェクトは読み込み時に生成します。`SpawnCharacters()` で Player を作った後に NPC、仲間、敵の順で生成します。既存の個体をその場でプレビューするには、生成時に `BindPreview(item.position, object)` を呼びます。参照先はシーン終了まで保持します。
- `SetInitialScene(std::make_unique<MeadowScene>())` や `RequestChange(std::make_unique<MeadowScene>())` のように具体型で渡すと、引数なしで構築できるシーンの再起動方法が自動登録されます。引数が必要なシーンや、渡す前に `unique_ptr<IScene>` に変換する場合は `SetReloadFactory([id] { return std::make_unique<StageScene>(id); });` のように再生成方法を指定します。再起動方法や保存先がない場合も **Save As...** が使えます。

### シーンごとの環境プリセット

KitGear 管理中のゲームを開発者モードで起動し、**F10 → Environment** を開きます。シーン ID があるとプリセット欄が表示されます。

1. **+ Preset** で現在の設定を複製します。例えば `Night` を入力して **Create** を押すと、編集中の変更を含めて新規保存し、そのプリセットに切り替わります。元のファイルは変わりません。
2. 時刻・天候・照明などを調整し、**Save** で選択中のファイルを更新します。**Reload** と **Discard changes** も選択中の設定が対象です。**Save As...** は別シーン用の標準環境を作る既存の操作です。
3. **Preset** で環境を即時に切り替えます。変更を残したい場合は切り替え前に **Save** してください。シーンの再起動時は常に **Default** から始まります。

`Default` は従来の `KitGear/Scenes/<SceneID>/Environment.json`、追加分は `KitGear/Scenes/<SceneID>/Environments/<PresetID>.json` です。標準ファイルがない場合、Default には編集開始時の設定を使います。追加 ID は英字で始まる英数字と単独のアンダースコアで指定し、同名ファイルは上書きできません。

ゲーム側では読み込み済みの環境に対して `env->SwitchPreset("Night")` または `env->SwitchPreset("Default")` を呼びます。読み込みに失敗した場合は現在の設定を維持し、`false` を返します。切り替え時に固定ライトとパーティクルを再設定するので、各ライトへのポインタは取得し直してください。

### JSON 読み込み後の演出

シーン曲は [Audio → BGM](../reference/toylib/12-engine-developer.md#bgm) で設定します。OniTaiji の Prologue と Field は同じ曲を指定しているため、移動時には曲の続きを再生します。Snow では別の曲に切り替わります。タイトルでは停止します。[演出中の一時的な曲変更](../reference/toylib/10-audio.md#bgm-と全体設定)もできます。

OniTaiji の Prologue では、冒頭のナレーションに [Environment.json](../../Game/OniTaiji/KitGear/Scenes/Prologue/Environment.json) のセピア効果を使います。イベント中の一時変更は次のように指定できます。

```cpp
// 例：イベント開始時に夜明けの晴天へ切り替える。
GetApp()->GetTimeOfDaySystem()->SetTime(6, 0);
GetApp()->GetEnvironmentSystem()->SetWeather(toy::WeatherType::CLEAR);
toy::PostEffectDesc effect;
effect.stage0 = {toy::PostEffectType::Bloom, 0.4f};
GetPostEffect().SetPostEffectOverride(effect);
```

この操作では保存用の開始時刻・天候・画面効果は変わりません。`GetEnvironment()` は環境がまだ読み込まれていなければ `nullptr` を返します。空と天候の表示には `sky` と `weather.overlay` を使います。

**F10 → Environment** では次の設定も保存できます。

- **Restore time on exit** をオンにするとシーン終了時に日付と秒まで復元します。オフなら時刻は引き継ぎます。どちらも進行速度と実行状態は元に戻ります。
- **Rain / snow / mist** で画面効果の量を調整します。視程は **Fog distance** で別に設定します。
- **Manual lighting & fog → Lighting** の **Default** は Weather で自動、None と Space で手動です。**Auto** または **Manual** を選ぶと Sky を変更しても指定を維持します。Default に戻して保存すると JSON の指定も解除されます。

**F4 → Environment** では現在の時刻や照明、霧の有効距離を確認できます。**Sun / Moon Preview** をオンにすると太陽と月を横から見た図が表示されます。

```cpp
// イベント終了時に画面効果だけを通常の再生に戻す。
GetPostEffect().SetPostEffectOverride(std::nullopt);
```

上書き中も元の画面効果のアニメーションは進みます。Environment のリセットやプリセット切り替えは、画面効果の設定や再生位置に影響しません。

### 配置と保存

1. F10 でゲームを止めます。行を選ぶとカメラが配置座標を向きます。Orbit と Distance で見やすい角度にします。
2. **+ Static**、**+ NPC**、**+ Companion**、**+ Spawn**、**+ Particle** で種類を選びます。選択中の座標、未選択なら原点に追加します。**Duplicate** は X を 1 ずらして複製します。Player は追加・複製・削除できません。
3. XYZ をドラッグするか、左右のボタンで 0.1 ずつ動かします。**Ground Snap** は原点の Y を地形の高さに合わせます。モデルの中心と足元が異なる場合は Y を微調整します。Yaw は度数法です。

   **Place on top** をオンにすると、指定した X・Z で地形と Ground が有効なオブジェクトの最上面を比較します。Y 欄は自動計算した高さを表示し、手入力値はそのまま保存します。床がない場合やオフに戻した場合は手入力値を使います。壁だけの小物や当たり判定のないメッシュは床になりません。

   固定位置の小物を先に配置し、自動配置の小物は Layout の順に積み上げます。箱の当たり判定があれば底面を合わせます。新規追加した床や地形の変更は **Save and restart** で反映します。敵は再出現時にも各地点で高さを取り直します。
4. 敵は難易度補正前の出現地点を編集します。Radius は複数体の配置半径、Max alive は同時出現数です。**Use group delay** で地点固有の待ち時間を解除します。新しい種類の初期再出現時間は 10 秒です。
5. **Save and restart** で配置を保存し、ステージを再起動します。追加・削除や出現設定は再起動後に反映します。外部変更があると上書きを中止します。ボタンにカーソルを置くと保存パスが分かります。実行用コピーに保存した場合は再ビルド前にソース側にも反映してください。

**Revert** は選択行、**Discard changes** は全配置を編集前に戻します。F10 で閉じると未保存の変更を破棄してゲームを再開します。**Reload** はディスクの設定でステージを再起動します。繰り返し配置は、各要素を個別に保存します。

起動時は地形・静的配置とキャラクター定義の読込後、`OnLayoutLoaded` とキャラクター生成の前に `ValidateLayout` を呼びます。開始できない条件には `report.BlockLayout(id, reason)` を使い、ゲーム側の入力・進行処理で `LayoutBlocked()` を確認します。編集やエラー表示のため、シーンの初期化は続行します。Player の既定値と戦闘要件は `SpawnLayoutPlayer` で検査し、失敗時は nullptr を返します。

`ReloadDefinitions(SceneReloadScope::Hud)` は HUD だけを再検査します。エディタの `CheckScene` は両方を検査し、下書きのエラーはプレイ中の判定に影響しません。

## 時間制のミニゲーム

`TimedRound round{25.f}` は開始待ちから始まります。移動や入力時に `Start()`、毎フレーム `Update(dt)`、被弾時に `Penalize(3)` を呼びます。演出には実時間 `Elapsed()`、記録にはペナルティ込みの `ScoreTime()`、HUD には `Remaining()` を使います。残りがゼロになると即座に TimedOut が確定し、同じフレームの `Clear()` では上書きされません。終了後は `Reset()` まで値が固定されます。
