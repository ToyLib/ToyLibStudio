# 第6章 KitWorld/Object

[ToyKit API リファレンス目次](README.md)

Object Designer の配置物と SceneCapture、C++ から配置するエフェクトを扱います。名前空間は `toy::kit` です。

| 作りたいもの | 使用する型と関数 | 所有者 |
|---|---|---|
| Object Designer で定義した配置物 | `ObjectDesc`、`PlaceObject` | シーンが配置先の Actor を管理 |
| 鏡、水面、HUD 用のカメラ | `IScene::RegisterSceneCapture`、`SceneCaptureDesc` | シーンが配置先の Actor を管理 |
| パーティクルやライトを持つ演出 | `EffectActorDesc`、`CreateActor<EffectActor>` | シーンが Actor を管理 |
| コードから生成し、表示や当たり判定を切り替える配置物 | [KitWorld/Prefab](02-kit-prefab.md) の `StaticObjectDesc`、`MakeStaticObject` | 呼び出し側が `unique_ptr<StaticObject>` を保持 |

## 局所照明の設定

[LocalLightDesc](../../../ToyKit/include/KitWorld/Light/LocalLightDesc.h) は `Point` と `Spot` の共通設定です。環境の `lighting.localLights[]` はワールド座標、`ObjectDesc::lights` と `StaticObjectDesc::lights` は Actor のローカル座標です。JSON の各要素には `type` を必ず指定し、名前・有効状態・位置・色・減衰などを同じ階層に保存します。Spot では位置と異なる `target` を選び、半角は `0 ≤ innerAngle ≤ outerAngle ≤ 90` にします。

[LocalLightJson.h](../../../ToyKit/include/KitWorld/Light/LocalLightJson.h) の `LocalLightJson` と `ParseLocalLight` が文字列に変換し、復元します。Actor への適用と再利用は [LocalLightRuntime.h](../../../ToyKit/include/KitWorld/Light/LocalLightRuntime.h) の `ApplyLocalLight` と `SyncLocalLights` が担当します。

Spot の **Cast shadow**（`castShadow`、既定はオフ）を有効にすると、影を落とすメッシュがそのライトの光を遮ります。環境、オブジェクト、キャラクター、パーティクルで共通です。メイン視点でカメラからの距離を影響半径で割った値が小さい順に、影を指定した最大2灯に適用します。残りのライトとシーンキャプチャにはスポットライトの影を適用しません。

`ParticleEffectDesc::light` は任意の1灯です。`ParticleRef::useLight = false` で配置ごとに抑止できます。`ProjectileCreateInfo::effect` と `EffectActor` は [EffectActorDesc](../../../ToyKit/include/KitWorld/Effect/EffectActorDesc.h) を共有します。`effect.light` の指定があれば `effect.particle` のライトを上書きし、`enabled = false` で消灯します。粒子を省略するとライトだけを配置できます。

[EffectActorJson.h](../../../ToyKit/include/KitWorld/Effect/EffectActorJson.h) の `EffectActorJson` と `ParseEffectActor` は、倍率と任意の粒子定義・ライトを一つの文字列にまとめて扱います。`ToyKit.EffectActor.1` の `particle` は粒子定義本体です。解決済みの定義を [AttachEffect](../../../ToyKit/include/KitWorld/Effect/EffectActorRuntime.h) に渡すと、既存の Actor にも適用できます。

既存のプロジェクトを移す際は環境の配列名を `localLights` に変更し、各要素の `data` 内の値を直接その要素に移し、`"type": "Point"` を追加します。ゲーム側の魔法の色は粒子 JSON の `light.color` に移します。旧形式は読み込めません。

## Object Designer の定義を配置する

[ObjectDesc.h](../../../ToyKit/include/KitWorld/Object/ObjectDesc.h) の `ObjectDesc` は、モデル、Billboard 画像、基本図形のいずれか一つ、描画設定、当たり判定、音、パーティクル、ライトを保持します。`ReadObject` と `SaveObject` で読み書きし、`ObjectJson` で保存内容を確認できます。

`ObjectDesc::useSceneRendering` が true のとき、`IScene` は配置時と環境変更時に `meshRendering.defaults` をメッシュへ適用します。JSON では `"useSceneRendering": true` と `toon`・`outline` の併記を禁止します。ビルボードには使用できません。独自に `PlaceObject` だけを呼ぶ場合は、シーン内の生成処理で `UseSceneRendering(actor)` を一度呼ぶと主メッシュが環境変更に追従します。シーン外では環境の共通値を `MeshComponent` に `Apply` してください。

基本図形は `ObjectDesc::primitive` に `PrimitiveDesc` を指定します。JSON では `model`、`texture`、`primitive` は排他です。`primitive` の例は `{"shape":"Box","size":[2,1,2],"color":[0.2,0.6,1],"mode":"Lit"}` です。回転、倍率、オフセット、影、判定箱はオブジェクト共通の設定です。[各形状の寸法](../../toykit/field.md#基本図形で目印を置く) から `ObjectDesc::PrimitiveBounds()` で原寸の箱を求め、`Bounds()` でオフセットと箱の倍率を反映します。

通常は [Object Designer](../../toykit/designers/object.md) で保存した定義を **Layout → Refresh Assets → + Static** から `Object/<ID>` として選びます。`IScene::ReloadDefinitions(SceneReloadScope::SpawnAssets)` が配置処理を登録するので、個別の生成関数は不要です。

[ObjectJson.h](../../../ToyKit/include/KitWorld/Object/ObjectJson.h) の `ResolveObject(catalog, desc)` が読み込み済みの粒子カタログから ID ごとに参照を解決し、`ObjectAsset` を返します。参照が見つからない場合は登録時にエラーになります。

[ObjectRuntime.h](../../../ToyKit/include/KitWorld/Object/ObjectRuntime.h) の `PlaceObject(actor, asset, item)` は、生成したばかりの Actor にコンポーネントを追加します。位置は `PlacementDesc`、倍率は配置側の指定があればその値、なければ定義の値を使います。回転はモデルの補正と配置時の回転を合成します。プレビューと配置処理は `ApplyObjectMesh` または `ApplyObjectBillboard` と、当たり判定の `ObjectDesc::Bounds` を共有します。

## StaticObject の取得と購読

`ObjectDesc::interaction` と `StaticObjectDesc::interaction` は同じ [InteractionSpec](../../../ToyKit/include/KitGameplay/Interaction/InteractionSpec.h) を使います。取得には `Events::Item::Collected` と登録済みの `itemId` が必要です。シーンに `IScene::BindInventory` で[所持品](../../toykit/inventory.md)を関連付けます。操作なしの配置には指定を省略します。

```cpp
StaticObjectDesc peach;
peach.model = "Definitions/Objects/peach.glb";
peach.interaction = InteractionSpec::Create(InteractionKind::Collect, "桃を拾う", "Peach");
peach.interaction->enabled = true;
RegisterStaticObject("Peach", peach); // DefineWorld で登録。Layout の targetId は配置ごとに一意にする。
```

上のモデル名は例です。`IScene::PlaceStaticObject(asset, item)` は Object Designer の定義を配置し、取得対象の寿命と操作をシーンで管理します。低水準の `PlaceObject` は表示の構築に成功すると true を返します。`StaticObject::Place` は同じ処理で Prefab を生成し、構築失敗時は空のポインターを返します。単体の生成だけではシーンに操作を登録しません。

`StaticObject::ConnectSceneSlot(bus, desc, handler)` は個体が接続を所有します。例えば扉が `Item.Collected` を購読して表示・衝突を切り替えられます。退場後は反応せず、破棄時に切断します。購読とフェーズの計数は独立しています。

## SceneCapture の登録と配置

Layout の `capturePresets` に必要な ID を列挙します。シーン初期化時に `SceneDefinitionResolver::LayoutAssets` が定義を解決し、配置前に登録します。実際に Layout や HUD で使用するまで Actor や RenderTexture は生成しません。

```json
{
  "capturePresets": ["Mirror", "Water", "PlayerCamera"]
}
```

C++ の Layout では `SceneLayoutDesc::capturePresets` に同じ ID を指定します。ファイルから解決した定義は登録前に調整できます。ID は変更できません。

```cpp
void FieldScene::ConfigureCapture(toy::kit::SceneCaptureDesc& preset)
{
    if (preset.id == "PlayerCamera")
    {
        preset.camera.fov = 60.f;
        preset.attachment.position = Vector3(0, 3, 0);
    }
}
```

同じ ID では、`DefineWorld()` で登録した C++ 定義、ゲームの `KitGear/Captures/<ID>.json`、[ToyKit の標準定義](../../../ToyKit/Assets/Templates/Captures) の順に優先します。読み込みに失敗したプリセットは警告を記録し、配置時には再読み込みしません。

C++ からは `SceneCaptureDesc` に固有の ID を付けて `RegisterSceneCapture(desc)` に渡せます。登録時に `Validate()` が値を検証します。同じ ID での定義の二重登録は例外になります。

[SceneCaptureJson.h](../../../ToyKit/include/KitWorld/Capture/SceneCaptureJson.h) の `LoadCapture(paths, id)` が保存先を解決します。文字列には `ParseCapture` と `CaptureJson`、ファイルには `ReadCapture` と `SaveCapture` を使います。[SceneCaptureRuntime.h](../../../ToyKit/include/KitWorld/Capture/SceneCaptureRuntime.h) の `AttachCapture` は定義を受け取ってカメラと表示面を生成します。水面の向き補正はここで行います。

定義は各 Captures ディレクトリの直下に `<ID>.json` として置きます。`ToyKit.SceneCapture.1` の `surface` には `tint`（RGB）と `scanlineStrength`（0〜1）も必ず指定します。無着色なら `[1, 1, 1]`、標準の走査線強度は `1` です。固定配置では `attachment` を省略できます。追従させる場合は [PlayerCamera.json](../../../ToyKit/Assets/Templates/Captures/PlayerCamera.json) と同じ項目をすべて記述し、ボーンを使わない場合も `"bone": ""` とします。

| 標準 ID | 使い方 |
|---|---|
| Mirror | 垂直な鏡。主カメラの反射視点で撮影 |
| Water | 水平な水面。空を反射 |
| Monitor | 固定カメラ。配置のローカル −Z 方向を撮影 |
| PlayerCamera | プレイヤーの上方 3 単位から前方を撮影。本人は撮影時のみ非表示 |
| RearView | 同じ位置からプレイヤーの後方を撮影 |
| MiniMap | プレイヤーの上方 50 単位から真下を透視投影。向きは固定 |

### Layout で板を置く

**Layout → + Static → SceneCapture** で登録済みのプリセットを選び、位置、Yaw、Scale を指定します。新規配置は World surface が有効です。Disabled にすると表示用の板を作らず撮影だけを行います。Asset default は定義の `surface.enabled` に従います。

配置した映像を HUD と共有する場合は、シーン内で一意の Capture ID を付け、保存後にシーンを再起動します。C++ からは `CaptureActor(id)` で取得できます。追従型の Attachment target は既定で Player です。NPC、仲間、通常の Static Object に Target ID を付けると追従対象に選べます。独自の配置処理では `BindPreview(item.position, actor)` などで登録します。

### HUD で映像を表示する

**HUD → Image → Source** で映像を選びます。

- **SceneCapture / Presets** は Layout への配置なしでカメラを生成します。例として雪原の [Snow.json](../../../Game/OniTaiji/KitGear/HUDs/Snow.json) は `"capturePreset": "PlayerCamera"` を使います。同じプリセットの Image は 1 台のカメラを共有し、最後の表示が消えると解放します。追従型は Player に紐付き、固定型は原点から撮影します。生成後は `HudCaptureActor(preset)` で取得できます。
- **SceneCapture / Instances** は `"captureId": "EntranceMirror"` のように Layout の配置名で映像を共有します。カメラは追加されません。撮影位置や追従先を個別に選びたい場合はこちらを使います。

HUD は撮影テクスチャを直接表示します。板の Surface エフェクトは適用されません。画像ファイル、プリセット、配置名はスロットごとに一つだけ指定します。

## エフェクトを配置する

[EffectActor.h](../../../ToyKit/include/KitWorld/Effect/EffectActor.h) の `EffectActor` は `toy::Actor` の派生クラスです。ワールド座標に単独で配置するか、`StaticObject` に取り付けます。取り付けた場合は親のローカル座標をワールド座標に変換して追従し、親が破棄されると自身も終了します。[焚き火の配置例](../../toykit/field.md) を参照してください。

## 配置 API の選択

[ObjectRuntime.h](../../../ToyKit/include/KitWorld/Object/ObjectRuntime.h) の ApplyObjectMesh はメッシュに定義を適用します。既存 Actor に配置情報も反映する場合は PlaceObject を使用します。[Brick の保存例](../../../Game/OniTaiji/KitGear/Objects/Brick.json) と [Designer の操作](../../toykit/designers/object.md) を参照してください。
