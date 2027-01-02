# 第7章 Environment

[機能目次](README.md) · [宣言索引](headers.md) · [RAW 教材](../../toylib/README.md)

[EnvironmentSystem](../../../ToyLib/include/Environment/EnvironmentSystem.h) は空と画面効果を生成し、ゲーム内時計に合わせて照明と霧を毎フレーム更新します。

## 空と天候

```cpp
#include "ToyLib.h"

void StartRain(toy::Application& app)
{
    app.GetTimeOfDaySystem()->SetTime(10, 0);
    app.GetEnvironmentSystem()->SetWeather(toy::WeatherType::RAIN, 0.5f);
}
```

- `TransitionWeather(type, intensity, durationSec)` で現在の見た目から指定秒数で天候を変えます。例えば `app.GetEnvironmentSystem()->TransitionWeather(toy::WeatherType::STORM, 1.f, 5.f);` は 5 秒で嵐にします。通常ポーズ中は停止し、会話中は進みます。
- 遷移中の `Settings().weather` は目標、`State()` は現在の描画値です。同じ天候・強度の再指定は遷移を維持し、別の目標なら途中の混合比から再開します。新しい目標に 0 秒を指定すると即時に切り替わります。強制的に確定する場合は `SetWeather` を使います。`Configure` と `Clear` も遷移を終了します。
- `SetWeather(type, intensity)` の強度は雨、雪、画面の霧に掛ける倍率です。範囲は 0〜1、省略時は 1 です。
- `WeatherFadeRemaining()` は天候遷移の残り秒数を返します。遷移していない場合は 0 です。デバッグモニターにも遷移先と残り秒数が表示されます。
- 有効な環境を一時的に切り替える場合は `auto snapshot = system->Capture();` で設定、天候の混合比と進行状況、雲や降水の経過時間を退避し、`system->Restore(snapshot);` で復元します。ゲーム内時計は復元せず、現在時刻で再評価します。
- `SetSky(SkyMode::Space)` で星空に切り替えます。`None` は空だけを消します。照明モードは維持されます。
- `Settings()` のコピーを編集し `Configure(settings)` でまとめて反映できます。`lighting.mode` を `LightingMode::Manual` にすると、指定した照明と霧色を保ちます。
- `State()` で描画と同じ[計算結果](../../../ToyLib/include/Environment/EnvironmentState.h)を参照できます。`Clear()` は空と画面効果を破棄し、開始前の照明と霧に戻します。

## 地面

[GroundPlaneComponent](../../../ToyLib/include/Environment/GroundPlaneComponent.h) は、初期状態でカメラの XZ 座標を中心に、一辺 2000 の水平な正方形を描きます。高さはワールド座標の Y = 0 です。遠くの端が見える場合は、霧の終了距離やカメラの描画距離に合わせて一辺を広げてください。

```cpp
auto* ground = actor.CreateComponent<toy::GroundPlaneComponent>();
ground->SetColor(Vector3(0.35f, 0.48f, 0.25f));
ground->SetHeight(0.0f);
ground->SetSize(2000.0f);
ground->SetTileSize(10.0f); // テクスチャを1回繰り返す長さ
```

`SetTexture(texture)` で画像を指定すると、ワールド XZ 座標を基準に繰り返し、指定色を乗算します。初期色は白です。照明と距離霧が適用され、`SetFogEnabled(false)` で地面だけ霧を無効にできます。

`SetFollowCamera(false)` で Owner の位置を中心に固定し、`SetHeight()` は Owner の Y 座標への加算値になります。Owner の回転とスケールは使いません。固定時は `GetGroundPolygons()` から地形登録用の三角形を2枚取得できます。追従時は空の配列を返します。ToyKit では [Stage の Ground Plane](../../toykit/field.md#水平な地形を追加する) で地形に登録できます。

## 海

[OceanComponent](../../../ToyLib/include/Environment/OceanComponent.h) は GroundPlaneComponent の配置と地形登録を引き継ぎます。単独で生成した場合はカメラの XZ に追従します。Stage から配置した海は固定です。

```cpp
auto* sea = actor.CreateComponent<toy::OceanComponent>();
sea->SetHeight(-7.f);
sea->SetSize(2000.f);
sea->SetDeepColor(Vector3(.015f, .12f, .26f));
sea->SetShallowColor(Vector3(.035f, .48f, .52f));
sea->SetWindDirection(Vector2(1.f, .3f));
sea->SetWaveScale(1.f);
sea->SetWaveSpeed(1.f);
sea->SetWaveStrength(.22f);
sea->SetReflectionStrength(.75f);
sea->SetSunGlitterStrength(1.f);
```

波はワールド座標から生成します。WaveScale を大きくすると波の間隔が狭くなり、WaveSpeed を 0 にすると動きが止まります。WaveStrength は水面の法線の傾きを調整します。海面の頂点と接地高さは変わりません。

既定では水色は視線と波の傾きで変化します。反射には霧の色、環境光、平行光を使います。周囲の物体の映り込みや浮力は計算しません。

`OceanHeightMap::Create` にワールド座標の地形三角形を渡し、生成したマップを `SetHeightMap` で指定します。`SetShoreSettings` で水深による色分けと白波を個別に有効にできます。マップがない場合は従来の描画に戻ります。

ToyKit は地形モデル全体を覆う 512×512 の高さマップを読み込み時に生成し、海面間で共有します。平面は対象外です。同じ XZ に複数の面が重なると最上面を採用します。地形のない場所は深い海として扱い、白波を出しません。動く物体や地形の変形には追従しません。

## 宇宙の背景

[SpaceDomeComponent](../../../ToyLib/include/Environment/SpaceDomeComponent.h) はカメラを中心に全天球の星空を描きます。時刻や照明は変更しません。星と天の川の生成処理は WeatherDome の夜空と共通です。同じカメラに表示するドームは一つにしてください。

```cpp
auto* space = actor.CreateComponent<toy::SpaceDomeComponent>();
toy::SpaceDomeSettings settings;
settings.rotationSpeed = 0.0f; // 回転を止める
space->SetSettings(settings);
```

ToyKit では **F10 → Environment → Time & weather → Sky → Space** で選択します。既存の `Environment.json` に追加する例です。

```json
{
  "sky": "Space",
  "space": {
    "starDensity": 0.8,
    "starBrightness": 1.2,
    "nebulaStrength": 0.5,
    "rotationSpeed": 0.01
  }
}
```

星の密度は 0〜1、明るさは 0〜5、星雲の強さは 0〜3、回転速度は −1〜1 rad/s です。負の速度で逆回転します。星雲の強さを 0 にすると星だけが残ります。Space の間は天候オーバーレイが非表示になり、Weather に戻すと元の設定を使います。`sky` を省略すると Weather になります。空を描画しない場合は `sky` に `None` を指定します。

## 空間に降る雪

画面全体の雪には `WeatherType::SNOW`、奥行きのある雪には `ParticleComponent` を使います。
