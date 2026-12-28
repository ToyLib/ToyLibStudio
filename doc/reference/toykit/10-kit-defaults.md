# 10. Desc と作品の既定値

Desc はシーンやキャラクターを作る前に、配置や見た目、振る舞いの設定をまとめる C++ の値型です。作品内で共通に使う初期値を [ProjectDefaults](../../../ToyKit/include/KitCore/ProjectDefaults.h) にまとめられます。C++ で直接作る場合も、JSON から読み込む場合も、個別の設定は同じ型のメンバーに書きます。

## 初期化と適用順

1. `GameApplication` は作品がマウントした定義ルートの直下から `DefinitionPaths::Defaults()` で `Defaults.json` を解決し、起動時に一度読み込みます。定義ルートやファイルがなければ Kit 標準値を使います。省略したセクションも同様です。
2. `ConfigureDefaults(ProjectDefaults&)` で作品共通の値を C++ から設定できます。JSON と同じ項目を指定すると C++ の値が優先されます。
3. `ConfigureGame` では `flow.Defaults()`、シーンの初期化中は `Defaults()` で同じ読み取り専用の値を参照します。再スタートでも再読み込みしません。
4. 必要な Desc をコピーし、個別の設定を重ねて `SetEnvironment`、`SetAudio`、`SetLayout`、`SetHudLayout`、`RegisterPlayer` や NPC の生成処理へ渡します。

```cpp
// GameApplication 派生クラス
void ConfigureDefaults(toy::kit::ProjectDefaults& defaults) override
{
    defaults.character.vision.fov = 75;
    defaults.audio.volume = 0;
}

// IScene 派生クラス
void DefineEnvironment() override
{
    auto env = Defaults().environment;
    env.time.running = false;
    SetEnvironment(std::move(env));
    SetAudio(Defaults().audio);
}
```

[StarRelay の RunScene](../../../Game/StarRelay/Scenes/RunScene.cpp) は各 Desc を値渡しで受け取り、主人公と師匠の設定を別々に変更します。`GameFlow` 単体では Kit 標準値を使います。作品の設定を使う場合は [ProjectDefaultsJson.h](../../../ToyKit/include/KitCore/ProjectDefaultsJson.h) をインクルードし、`GameFlow flow(&app, LoadProjectDefaults(paths));` のように渡します。単独のシーンプレビューでは `IScene::Init` で読み込みます。作品アプリの `ConfigureDefaults` が呼ばれるのは `GameApplication` 経由の起動時です。

作品の既定値は明示的にコピーした箇所にだけ適用されます。通常の `CharacterDesc{}` や個別ファイルの読み込み、ほかの作品には影響しません。配列はコピー後に追加するか置き換えるかを作品が決めます。星や HUD の枠を追加する場合は、共通設定と ID が重複しないようにします。

## JSON の構成

[Defaults.json](Defaults.json) は Kit 標準値を記載したテンプレートです。空の `{}` でも現在の結果は同じです。明記した値は Kit の標準値が将来変わっても固定されます。次の例では視野角、時刻の進行、音量だけを指定します。

```json
{
  "character": { "vision": { "fov": 75 } },
  "environment": { "time": { "running": false } },
  "audio": { "volume": 0 }
}
```

| JSON キー | C++ の型 | 主な項目と省略時の扱い |
|---|---|---|
| `character` | [CharacterDesc](../../../ToyKit/include/KitCharacter/Definition/CharacterDesc.h) | `body` は当たり判定、`vision` は視界、`appearance` は外見、`motions` はクリップ番号。視野角は 60 度、距離は 15。既定値では ID とモデルを空にできます。バージョンを明記する場合は 13 です。 |
| `environment` | [EnvironmentDesc](../../../ToyKit/include/KitScene/EnvironmentDesc.h) | `time`、`weather`、`sky`、`space`、`lighting`、`fog`、`particles`。正午から開始し、空は Weather。照明の自動制御を省略すると空の種類から決まります。 |
| `layout` | [SceneLayoutDesc](../../../ToyKit/include/KitScene/SceneLayoutDesc.h) | `ground` は C++ の `grounds`、`staticObjects` は [基本図形を含む配置物](06-kit-object.md)、`markers` は地点、`player` と `npcs` は配置。地形・配置の回転は四元数 `[x,y,z,w]`。地形の `scale` は均一倍率、`axisScale` は軸別倍率です。 |
| `audio` | [SceneAudioDesc](../../../ToyKit/include/KitScene/SceneAudioDesc.h) | `mode` は Continue、Stop、Play。既定は Continue、音量 1、フェードイン 0 秒。Play では `file` に曲を指定します。 |
| `hud` | [HudLayoutDesc](../../../ToyKit/include/KitUI/HUD/HudLayoutDesc.h) | `id` と `slots` は既定値では空にできます。バージョンは 1。枠を追加する場合は [HUD の定義](08-kit-hud.md) に従い、ID、種類、配置を指定します。 |

`layout.ground` の各要素は `GroundDesc` に対応します。`planeSize` を指定した平面では、`cameraFloor` で追従カメラの高さ制限を設定できます。省略すると `ResolveCameraFloor()` は `ocean` の値を使います。[平面と海の設定例](../../toykit/field.md#ground) も参照してください。

セクション内の固定キーは各 Desc の JSON と同じ規則で検証します。例えば `layout.nameBoard` を書く場合は `maxDistance` と `fadeDistance` の両方が必要です。未知の固定キーはエラーです。作品固有の整数名は `character.parameters` と `character.combat.hitParameters` で使えます。

未指定に意味がある項目はキーを省略します。例えば `combat` を省略すると攻撃判定なし、`"combat": {}` は標準の戦闘設定です。役割による制約も適用されます。Player と NPC が共有する既定値には、Player 専用の `player` を入れず、個別定義で設定します。詳細は [キャラクター定義](05-kit-character.md) を参照してください。

## API とエラー処理

| 関数 | 用途 |
|---|---|
| `LoadProjectDefaults(paths)` | `DefinitionPaths` で 5 種類を一括で読み込みます。既存ファイルの読み込みや検証に失敗するとパスを含む例外を送出し、起動時はシーン登録前に停止します。 |
| `ParseProjectDefaults(json)` | メモリ上の JSON 文字列を同じ規則で読み込みます。 |
| `ProjectDefaultsJson()` | Kit の標準値からテンプレートの JSON 文字列を生成します。 |
| `ProjectDefaultsJson(defaults)` | C++ で設定した作品の既定値を JSON 文字列にします。`cameraFloor` は未指定なら省略し、明示した `false` も保存します。 |
| `GroundDesc::ResolveCameraFloor() const` | 追従カメラの高さ制限が有効かを `bool` で返します。未指定の場合だけ Plane ならオフ、Ocean ならオンになります。 |

読み込みが完了してから結果が返るため、途中で失敗しても一部だけが作品に適用されることはありません。ファイルを使わない作品は `ConfigureDefaults` だけで共通の値を設定できます。

## 環境とキャラクターのライトを指定する

`ProjectDefaults{}` では次の配列はどちらも空です。`ProjectDefaultsJson()` は環境の `localLights` を `[]` で出力し、キャラクターの `lights` は空なら省略します。

| 設定先 | 配列の要素 | 位置と照射先の基準 |
|---|---|---|
| `environment.lighting.localLights` | [LocalLightDesc](../../../ToyKit/include/KitLight/LocalLightDesc.h) | ワールド座標 |
| `character.appearance.lights` | [CharacterLightDesc](../../../ToyKit/include/KitCharacter/Definition/CharacterDesc.h) | `bone` が空または省略なら Actor、指定時はそのボーンのローカル座標 |

次の JSON は地面の原点を真上から照らし、キャラクターの剣には消灯状態の点光源を取り付けます。`ParseProjectDefaults` にそのまま渡せます。

```json
{
  "environment": {
    "lighting": {
      "localLights": [
        {
          "name": "StageSpot",
          "type": "Spot",
          "position": [0, 5, 0],
          "target": [0, 0, 0],
          "radius": 10,
          "innerAngle": 12,
          "outerAngle": 24,
          "castShadow": true
        }
      ]
    }
  },
  "character": {
    "appearance": {
      "lights": [
        {
          "bone": "sword",
          "light": { "name": "SwordHit", "type": "Point", "enabled": false }
        }
      ]
    }
  }
}
```

キャラクターのライトには個体内で重複しない空でない名前を付けます。上の例では `character.SetLightEnabled("SwordHit", true)` で点灯できます。指定ボーンが見つからない間は光りません。複数のモデルで既定値を共有する場合は、既定値をコピーしてから、剣を持つキャラクターにだけライトを追加できます。

`enabled` は既定で `true`、スポットライトの `castShadow` は既定で `false` です。保存時は `castShadow` が有効な場合だけキーを出力します。[ライトの設定と描画上限](06-kit-object.md) も参照してください。

## 平面のカメラ設定を既定値に戻す

`ProjectDefaults` の `layout.grounds` に登録した平面ごとに指定します。次の例では、海面下へ移動できるようにした後、地形種別に応じた既定値に戻します。

```cpp
toy::kit::ProjectDefaults defaults;
auto& sea = defaults.layout.grounds.emplace_back();
sea.planeSize = 2000.f;
sea.ocean = true;
sea.cameraFloor = false;
const auto json = toy::kit::ProjectDefaultsJson(defaults);  // cameraFloor は false
sea.cameraFloor.reset();  // 未指定に戻す
const bool enabled = sea.ResolveCameraFloor();  // Ocean なので true
```

`cameraFloor.has_value()` は明示指定の有無を返します。実際の有効・無効を調べるときは `ResolveCameraFloor()` を使います。
