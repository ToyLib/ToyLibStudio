# 10. Desc と作品の既定値

Desc はシーンやキャラクターを作る前に、配置や見た目、振る舞いの設定をまとめる C++ の値型です。作品内で共通に使う初期値を [ProjectDefaults](../../../ToyKit/include/KitCore/ProjectDefaults.h) にまとめられます。C++ で直接作る場合も、JSON から読み込む場合も、個別の設定は同じ型のメンバーに書きます。

## 初期化と適用順

1. `ProjectDefaults{}` で各 Desc の Kit 標準値を得ます。
2. 作品の JSON を使う場合は、起動時に `LoadProjectDefaults(file)` を一度呼びます。省略したセクションには Kit 標準値が入ります。
3. 必要な Desc を値でコピーし、シーンやキャラクター固有の項目を設定します。後から書いた `0` や `false` も有効です。
4. 完成した Desc を `SetEnvironment`、`SetAudio`、`SetLayout`、`SetHudLayout`、`RegisterPlayer` や NPC の生成処理へ渡します。

```cpp
#include "ToyKit.h"

// GameApplication::ConfigureGame 内
const auto file = GetAssetManager()->ResolvePath(toy::Mount::Assets, "Defaults.json");
flow.RegisterScene(RunScene::SceneID, [defaults = toy::kit::LoadProjectDefaults(file)] {
    return std::make_unique<RunScene>(defaults);
});
```

[StarRelay の初期化](../../../Game/StarRelay/GameApp.cpp) ではファクトリーが読み込んだ値を保持します。やり直すときも同じ値で [RunScene](../../../Game/StarRelay/Scenes/RunScene.cpp) を作ります。ファイル変更を反映するには実行先の Assets を更新してアプリを再起動します。

```cpp
// 同じ作品の 2 体に視野角を引き継ぎ、片方の距離だけ変更する例
auto toby = defaults.character;
auto master = defaults.character;
toby.vision.distance = 40;
```

作品の既定値は明示的にコピーした箇所にだけ適用されます。通常の `CharacterDesc{}` や個別ファイルの読み込み、ほかの作品には影響しません。配列はコピー後に追加するか置き換えるかを作品が決めます。StarRelay は星や HUD の枠を追加するため、共通設定には同じ ID を使わないでください。

## JSON の構成

[StarRelay の Defaults.json](../../../Game/StarRelay/Assets/Defaults.json) は Kit 標準値を記載したテンプレートです。空の `{}` でも現在の結果は同じです。明記した値は Kit の標準値が将来変わっても固定されます。次の例では視野角、時刻の進行、音量だけを指定します。

```json
{
  "character": { "vision": { "fov": 75 } },
  "environment": { "time": { "running": false } },
  "audio": { "volume": 0 }
}
```

| JSON キー | C++ の型 | 主な項目と省略時の扱い |
|---|---|---|
| `character` | [CharacterDesc](../../../ToyKit/include/KitCharacter/CharacterDesc.h) | `body` は当たり判定、`vision` は視界、`appearance` は外見、`motions` はクリップ番号。視野角は 60 度、距離は 15。既定値では ID とモデルを空にできます。バージョンを明記する場合は 13 です。 |
| `environment` | [EnvironmentDesc](../../../ToyKit/include/KitScene/SceneEnvironment.h) | `time`、`weather`、`sky`、`space`、`lighting`、`fog`、`particles`。正午から開始し、空は Weather。照明の自動制御を省略すると空の種類から決まります。 |
| `layout` | [SceneLayoutDesc](../../../ToyKit/include/KitScene/SceneLayoutDesc.h) | `ground` は C++ の `grounds`、`staticObjects` は [基本図形を含む配置物](06-kit-object.md)、`markers` は地点、`player` と `npcs` は配置。地形・配置の回転は四元数 `[x,y,z,w]`。地形の `scale` は均一倍率、`axisScale` は軸別倍率です。 |
| `audio` | [SceneAudioDesc](../../../ToyKit/include/KitScene/SceneAudio.h) | `mode` は Continue、Stop、Play。既定は Continue、音量 1、フェードイン 0 秒。Play では `file` に曲を指定します。 |
| `hud` | [HudLayoutDesc](../../../ToyKit/include/KitUI/HUD/HudLayoutDesc.h) | `id` と `slots` は既定値では空にできます。バージョンは 1。枠を追加する場合は [HUD の定義](08-kit-hud.md) に従い、ID、種類、配置を指定します。 |

`layout.ground` の各要素は `GroundDesc` に対応します。`planeSize` を指定した平面では、`cameraFloor` で追従カメラの高さ制限を設定できます。省略すると `ResolveCameraFloor()` は `ocean` の値を使います。[平面と海の設定例](../../toykit/field.md#ground) も参照してください。

セクション内の固定キーは各 Desc の JSON と同じ規則で検証します。例えば `layout.nameBoard` を書く場合は `maxDistance` と `fadeDistance` の両方が必要です。未知の固定キーはエラーです。作品固有の整数名は `character.parameters` と `character.combat.hitParameters` で使えます。

未指定に意味がある項目はキーを省略します。例えば `combat` を省略すると攻撃判定なし、`"combat": {}` は標準の戦闘設定です。役割による制約も適用されます。Player と NPC が共有する既定値には、Player 専用の `player` を入れず、個別定義で設定します。詳細は [キャラクター定義](05-kit-character.md) を参照してください。

## API とエラー処理

| 関数 | 用途 |
|---|---|
| `LoadProjectDefaults(file)` | ファイルから 5 種類を一括で読み込みます。失敗時はパスを含む例外を送出します。 |
| `ParseProjectDefaults(json)` | メモリ上の JSON 文字列を同じ規則で読み込みます。 |
| `ProjectDefaultsJson()` | Kit の標準値からテンプレートの JSON 文字列を生成します。 |
| `ProjectDefaultsJson(defaults)` | C++ で設定した作品の既定値を JSON 文字列にします。`cameraFloor` は未指定なら省略し、明示した `false` も保存します。 |
| `GroundDesc::ResolveCameraFloor() const` | 追従カメラの高さ制限が有効かを `bool` で返します。未指定の場合だけ Plane ならオフ、Ocean ならオンになります。 |

読み込みが完了してから結果が返るため、途中で失敗しても一部だけが作品に適用されることはありません。ファイルを使わない作品は C++ で `toy::kit::ProjectDefaults defaults{};` を作って必要な値を直接設定できます。

## 環境とキャラクターのライトを指定する

`ProjectDefaults{}` では次の配列はどちらも空です。`ProjectDefaultsJson()` は環境の `localLights` を `[]` で出力し、キャラクターの `lights` は空なら省略します。

| 設定先 | 配列の要素 | 位置と照射先の基準 |
|---|---|---|
| `environment.lighting.localLights` | [LocalLightDesc](../../../ToyKit/include/KitLight/LocalLightDesc.h) | ワールド座標 |
| `character.appearance.lights` | [CharacterLightDesc](../../../ToyKit/include/KitCharacter/CharacterDesc.h) | `bone` が空または省略なら Actor、指定時はそのボーンのローカル座標 |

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
