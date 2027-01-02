# Object Designer で小物を作って配置する

[Designer 一覧](README.md)

[制作ガイド](../../../doc/toykit/README.md) · [KitGear の準備](../../../doc/toykit/character-workflow.md) · [地形と配置](../../../doc/toykit/field.md)

ランチャーの **ToyKit Gear → Asset Designer → オブジェクト** を開きます。左のツリーでオブジェクトを選択します。ここでは OniTaiji のモデルを使い、上に乗れるレンガを作ります。

## 配置ごとに音を切り替える

StageDesigner で配置した小物を選び、「配置時に音を再生」を変更します。保存後にシーンを再読み込みすると反映されます。山岳では常設の Campfire と点火用の Beacon を無音で配置し、点火した Beacon だけを再生します。

`Object/` の配置で `PlacementDesc::playSoundOnSpawn` をオフにすると、音声ファイル、ループ、音量、3D 設定を保ったまま無音で開始します。省略時はオンです。配置 ID があれば、実行中に `IScene::SetPlacementSoundEnabled(id, true)` で再生し、`false` で停止できます。戻り値は音源が見つかったかを示します。再生中に再度オンにしても曲頭には戻りません。

## 決定ボタンで拾える小物を作る

1. Object Designer でモデル、画像または基本図形を選び、**インタラクション** タブで **操作を設定** にチェックを入れます。種類は「取得」、発行シグナルは `Item.Collected` です。**アイテム ID** で[登録済みの桃](../inventory.md)（`Peach`）を選び、**操作案内** に「桃を拾う」を設定します。ボタン名はゲーム側が付けます。半径は高さを含む距離です。接地を必須にすると空中では拾えません。
2. いつでも拾える小物は **初期状態で有効** をオンにして保存します。特定のフェーズでのみ拾わせる場合はここをオフにします。**操作を設定** を外すと取得設定自体が削除されます。
3. Layout Designer でアセットを更新し、**+ Static** から `Object/Peach` を配置します。追加・複製時に配置ごとの **Target ID** が付きます。既存の配置に後から取得設定を追加したときは、空欄の ID を補います。
4. Game Flow Designer のフェーズ詳細で `Object/Peach` にチェックすると、この型を一括で有効にできます。配置 ID の個別設定があればそちらが優先されます。進行条件は [フェーズ遷移](../phases.md) の `Item.Collected` に `itemId` と回数を設定します。

ゲームで操作案内を確認し、決定ボタンを押します。最寄りの候補が案内から変わったときは押し直します。取得した配置はシーンを開き直すまで復活しません。

**鬼退治のサンプル**　[Peach.json](../../../Game/OniTaiji/KitGear/Objects/Peach.json) は [Peach.glb](../../../Game/OniTaiji/KitGear/Objects/Peach.glb) を使います。Field では敵が落とす桃に生成時に配置 ID が付きます。基本の操作は無効で、Game Flow Designer の Field → Exploration だけで `Object/Peach` を有効にしています。配置を増やす場合も取得設定は1件です。必要な個数は FieldPeaches の所持者数と Exploration → MidBoss の取得回数を合わせて変更します。

## 物にライトを取り付ける

**Lights → Add point light** で点光源、**Add spot light** でスポットライトを追加します。**Light guides** で点光源の半径、スポットの内外角と照射先を確認できます。

- **Position** は Object の原点からの相対位置です。原点に置くなら `0, 0, 0` のままにします。
- **Spot** の **Target** も同じ原点から指定します。街灯なら Position を `0, 5, 0`、Target を `0, 0, 0` にすると足元を照らします。内角と外角は中心軸からの半角（度）です。
- 移動・回転・拡縮は取り付け位置と照射先に反映されます。**Radius** はワールド単位です。**Remove light** でそのライトだけを削除します。
- **Particles → Use particle light** を外すと、配置した粒子の付属光を抑止できます。OniTaiji の Campfire は Object 側に1灯を持ち、Fire の付属光をオフにしています。

Point と Spot の登録数に上限はありません。カメラから光源までの距離を Radius で割った値が小さい順に、合わせて最大16灯を描画します。物体と独立した照明は Scene Viewer の **Environment** に配置します。

## 基本図形で足場を作る

1. **New → Primitive → Box** を選び、ID を `Platform` にします。モデルファイルは不要です。
2. **Size** を `4, 1, 2`、**Visual offset** を `0, 0.5, 0` にすると底面が配置座標にそろいます。色と描画モードを選びます。
3. **Box collider** で **Ground** と **Wall** をオンにして、**Show box** で確認します。箱だけを調整するには **Box offset** と **Box scale** を使います。
4. **Save** で保存し、ゲームの **F10 → Layout → Refresh Assets → + Static → Object/Platform** から配置します。Layout を保存してシーンを再起動します。

**Shape** で Box、Sphere、Plane、Cylinder、Cone、Capsule、Ring、Grid を切り替えられます。Ring は内半径を 0 にすると円盤になります。Grid は線表示専用です。球や円柱にも箱型の判定を使います。Plane、Ring、Grid の判定箱は上面を Y=0 とし、下に 0.01 の厚みを取ります。

## レンガを作る

1. **Game** で OniTaiji を選びます。`Game/<ゲーム名>/KitGear/` または `Sandbox/<ゲーム名>/KitGear/` があるゲームが候補です。1 件なら自動で開きます。
2. **New → Mesh → Definitions/Objects/brick.glb** を選び、ID に `StepBlock` と入力します。ID は英字で始め、半角英数字とアンダースコアを使います。サブフォルダをまたいで同じ ID を付けないでください。
3. **Scale** を 4 にします。**Frame mesh** でモデルを画面に収め、ドラッグで視点を回転し、ホイールで拡大・縮小します。**Grid** で床と原点の軸を表示できます。
4. **Box collider** の **Wall**、**Ground**、**Ceiling** をオンにします。**Show box** で水色の枠を表示し、側面、上面、下面を確認します。すべてオフなら薄い枠は目安で、ゲームに当たり判定は付きません。
5. **Save** で `KitGear/Objects/StepBlock.json` を保存します。

## 画像から Billboard を作る

1. **New → Texture** でゲームの `KitGear/Textures` または標準の `ToyKit/Textures` から画像を選びます。例えば `ToyKit/Textures/Field/tree.png` はコピーせずに全ゲームから参照できます。ゲーム用に編集したいときは Gear Config から複製できます。
2. 読み込みと同時にプレビューが開きます。既定は下中央（BottomCenter）を原点に、1 ピクセルを 0.01 ワールド単位で表示します。**Frame image** で表示範囲を合わせ直せます。
3. **Facing** で向き、**Pivot** で基準点、**Shading** で照明、**Fog** と **Alpha mask** で霧と切り抜きを設定します。**Image offset** は画像と判定箱を一緒に動かします。箱はカメラと一緒には回転しません。初期の奥行きは画像の幅と同じです。木の幹などは **Box scale** で細くしてください。
4. ID を確認して **Save** します。保存先はゲーム側の `KitGear/Objects/<ID>.json` です。OniTaiji の [Object/Tree](../../../Game/OniTaiji/KitGear/Objects/Tree.json) は従来の配置と当たり判定に合わせて Center を使っています。

## 簡易影を付ける

**Simple shadow** をオンにし、**Shadow mode** で影の形を選びます。画像とモデルの両方に使えます。

- **Contact** は円形の接地影です。新規作成時はこのモードです。
- **Directional** は根元を固定し、平行光の進む側だけを伸ばします。**Max stretch** はその側の半径の上限倍率です（1〜8、既定 3）。太陽が低いほど影が長くなり、地平線付近では薄い接地影へ戻ります。夜間は月の方向には伸びません。**Preview light** で光源の方位角と仰角を変えて確認できます。この角度は保存されません。

**Shadow scale** は表示物の幅・奥行きの大きい方に対する倍率、**Shadow alpha** は濃さです。**Save** でオブジェクトに保存します。モデル用の **Shadow** と二重に影が付く場合は片方をオフにしてください。

プレビューでは表示物の底面を床とみなします。ゲームでは影の面を分割して地形や床に沿わせます。影の中心に床がない場所では表示されません。

## ゲームに配置する

1. 同じ作業ディレクトリからゲームを起動し、**F10 → Layout → Refresh Assets** を押します。
2. **+ Static → Object/StepBlock** を選択し、位置と向きを調整します。モデルのファイル名を直接選ぶと、表示専用のメッシュが置かれます。既存の煉瓦と同じ設定で配置する場合は [Object/Brick](../../../Game/OniTaiji/KitGear/Objects/Brick.json) を選びます。
3. **Save and restart** で反映し、横から押しても通り抜けず、ジャンプで上に乗れることを確認します。既存の定義を更新した場合は **Reload** で再生成します。未保存の配置があれば先に保存してください。

Layout の `staticObjects` に保存される例です。

```json
{
  "staticObjects": [
    { "type": "Object/StepBlock", "position": [3, 0, 2], "rotation": [0, 0.70710678, 0, 0.70710678] }
  ]
}
```

配置の rotation（Quaternion の x, y, z, w） は定義の回転に加わります。配置側で scale を指定した個体はその値を使い、省略した個体は定義の Scale に従います。

## シーンの画風を使う

OniTaiji のメッシュ配置物は **Use scene rendering** をオンにしています。新しいメッシュでもこの項目をオンにすると、[Environment → Mesh rendering](../CharacterRendering.md) の共通の Toon、輪郭幅、輪郭色を使えます。キャラクター ID ごとの例外は適用されません。影は個別に設定できます。

**Preview environment** でシーンやプリセットを選んで画風を確認します。この選択は保存されません。シーン連動をオンにしても、保存前にオフに戻せば個別の Toon と輪郭設定（色の周期を含む）が復元されます。連動をオンにしたまま保存すると個別設定は削除されます。固有の設定を使う場合は連動をオフにします。

## 調整できる項目

| 項目 | 操作 |
|---|---|
| Model | KitGear/Objects、KitGear/Models、ToyKit/Models 以下のメッシュを選択。モデルだけを変更すると他の設定は残ります |
| Rotation / Visual offset | 回転は XYZ の度数。オフセットでモデルと箱をまとめて原点からずらします |
| Toon / Shadow | Toon はシーン連動がオフのときに設定できます。Shadow は影の描画を切り替えます |
| Box offset / Box scale | モデルのローカル座標で箱の中心と各軸の倍率を調整。Fit to mesh でモデルの外接箱に戻します |
| Outline | Factor が 1 なら輪郭なし。Cycle (sec) が 0 なら開始色を固定し、正なら開始色から終了色まで繰り返し変化します。 |
| Spatial sound | KitGear/SE または ToyKit/SE の WAV を試聴し、音量とループを指定。ゲームでは配置地点から再生します |
| Gravity | ゲーム内で重力を適用し、箱の底を地面に合わせます。Designer では原点でプレビューします |
| Particles | [Particle Designer](particle.md) の定義を + Particle で追加します。Offset はモデル倍率に依存しないワールド単位です。Scale で粒の大きさを調整し、Remove で解除します |

[Object/Campfire](../../../Game/OniTaiji/KitGear/Objects/Campfire.json) は薪のモデルに炎の画像とループ再生する燃焼音を組み合わせています。周囲を照らす固定光源は Field の Environment で管理しています。焚き火を動かしたときは光源の位置も調整してください。

**Object** で既存の定義を開き、**Save As...** で別 ID に複製できます。上書き前にはバックアップを作ります。外部で変更された場合は Reload で読み直すか、Save As... で編集内容を別名で残します。ツールを終了する前に保存してください。
