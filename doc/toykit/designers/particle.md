# Particle Designer

[Designer 一覧](README.md)

ランチャーの **ToyKit Gear → Asset Designer → パーティクル** でゲームを選びます。候補には `Game/<ゲーム名>/KitGear/` または `Sandbox/<ゲーム名>/KitGear/` があるゲームが並びます。

## 発生位置にライトを付ける

**Effect light → Attach light** をオンにすると、エフェクト1つに Point または Spot を1灯設定できます。Position と Target は発生位置を基準に指定します。**Preview floor** で床への光の広がりを、**Light guides** で半径や照射角を確認できます。床とガイドはゲームには保存されません。

**Pause** 中は点灯状態を保ち、**Stop** 後は粒子の寿命が尽きるまで光ります。**Clear** は即座に消灯します。再編集や再生では同じライトを再利用します。OniTaiji の FireBall、Explosion、Heal を開くと色の設定を確認できます。

## 作成と確認

1. `KitGear/Textures/` に PNG、JPEG、BMP のいずれかを置きます。サブフォルダも検索します。
2. **New** で新規作成するか、**Particle** で既存の定義を選びます。**Texture** と **Mode** を選択します。
3. ドラッグで視点を回転し、ホイールで拡大します。見失ったら **Frame effect** を押します。値を変えると再生が始まります。短い演出は **Play / Restart** で繰り返し確認できます。**Pause / Resume** で一時停止・再開、**Stop** で新規発生を停止、**Clear** で即時消去します。
4. **ID** に英字で始まる英数字とアンダースコアの名前を付けて **Save** します。保存先は `KitGear/Particles/<ID>.json` です。既存の演出を元に別の演出を作るには **Save As...** を使います。

| Mode | 動き | OniTaiji の例 |
|---|---|---|
| Spark | 全方向に広がる | FireBall、Explosion |
| Water | 下向きに広がり、重力で加速する | WaterSplash |
| Smoke | 上向きに広がり、Lift で加速する | Fire、Heal |
| SnowField | Field size の範囲に降る。Wind で流れを決める | Snow |

**Particle life** は粒ごとの寿命です。**Loop** を外すと **Duration** 秒で演出全体が停止します。**Warm start** は最初から粒が出た状態にします。**Tint** は画像に掛ける色、**Opacity** は不透明度です。炎や光は加算合成、雪は通常のアルファ合成が出発点になります。

## 同じ定義を使い分ける

| 目的 | 操作 |
|---|---|
| 物に付ける | Object Designer の **Particles → + Particle** で選び、Offset と Scale を調整します。複数追加できます。Offset はモデル倍率に依存しないワールド単位です |
| 地点に置く | **F10 → Layout → + Particle** で選び、位置と粒の倍率を設定します。候補が古い場合は **Refresh Assets** を押します。新規配置は保存してシーンに入り直すと反映されます |
| シーンに降らせる | **F10 → Environment → Particles → + Particle** で選びます。Follow camera をオンにするとカメラを中心に発生します。変更はその場で確認できます |
| イベントで再生する | IScene の派生クラスから `PlayParticle("Explosion", position);` を呼びます。時間指定の演出は終了後に自動で片付きます |

定義を変更すると、同じ ID を使うすべての配置に次回の読み込みから反映されます。Object Designer と Environment は **Replay** で再読み込みできます。OniTaiji の火球と回復は C++ で移動と再生タイミングを制御し、見た目は `toy::kit::LoadParticle` で取得します。
