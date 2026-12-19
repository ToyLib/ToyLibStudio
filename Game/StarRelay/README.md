# Star Relay

Studio のプロジェクトは `StarRelay`、シーンと HUD の ID は `Run`。
ビルド先で `./GameApp --game StarRelay` を実行する。

## Studio での編集

- `Characters/Toby.json` はプレイヤー、`Characters/Master.json` は星の届け先。プレイヤーを替えるには、Character Designer で Player 役の定義を保存し、F10 → Layout → Player → Player character で選び、Save JSON + restart を押す。未指定時は Toby を使う。
- `Scenes/Run/Layout.json` の player で開始地点を指定する。npcs に Master を最低 1 人配置する。
- F10 → Layout → + Marker で **Group** を `Stars` にすると星が増え、必要な回収数も変わる。ID は自由に付けられる。
- トゲを増やすには終点と始点を追加し、始点の **Group** を `Spikes` にして **Route to** で終点を選ぶ。終点の Group は空欄でよい。**Period (s)** は往復にかかる秒数、**Phase (deg)** は開始位相（0 で中点から終点へ、90 で終点から出発）。**Save JSON + restart** で反映する。
- **F10 → Stage → Custom bounds** でプレイ範囲を設定する（初期値は X ±16、Z ±9）。**Layout → Top View** の水色の枠内に星とトゲを置く。高さは地形に合わせる。
- 固定カメラを変えるときは **Layout → + Marker** で `CameraEye`（視点）と `CameraTarget`（注視点）を追加する。Group は空欄でよい。片方がない場合や同じ座標の場合は地形の原点付近を見下ろす既定の構図を使う。
- `Scenes/Run/Environment.json` で時刻や照明を、`HUDs/Run.json` で表示位置や色、フォントを調整する。Controls の操作説明は F10 → HUD の Fixed text で編集できる。Score、Goal、Pulse の値と Deliver の表示条件はゲーム側で更新する。Header と Footer の子要素は親からの相対位置で指定する。

## 師匠の出迎えを試す

Character Designer で StarRelay の [Master](Studio/Characters/Master.json) を開き、Test Character でターゲットを動かす。

1. 水平距離が 3.5 以内になると、条件 `StarRelay.InDeliveryRange` が成立して Waiting から Greeting に切り替わる。星を持っていなくても出迎える。
2. C++ 行動 `StarRelay.Welcome` が入場時に [Welcome.lua](Assets/Scripts/Welcome.lua) の `onWelcome(self)` を呼ぶ。`self.game:watchCourier(1.5)` は 1.5 秒間だけ相手の方向を向くように要求する。0 にすると追わない。
3. 距離が 4 を超えるか、Target present をオフにすると Waiting に戻る。もう一度近づくと出迎えが始まる。

[Delivery.cpp](Scenes/Delivery.cpp) で StarRelay の NPC に行動と条件を登録する。Lua 関数は **API Reference → Combat / Game → Notify** に掲載される。Welcome.lua は C++ 行動が所有する通知用スクリプトで、編集後はテストを Restart して読み直す。通常の NPC の Lua ステートからはこの関数を呼べない。

プレビューに必要なのは師匠の待機モーション、ターゲットと Welcome.lua。星の数や HUD は参照しない。実際に星を渡せるかどうかは引き続き RunScene が決める。

## シーンの検査

**F10 → Check** で保存前の配置と HUD を確認できる。師匠がいない、星がゼロ、プレイヤー・師匠・星・トゲの巡回端点が範囲外、トゲに終点がない、カメラの指定が不完全、といった場合はファイル名と対象 ID を表示する。HUD は 7 枠の ID・型と Create widget を確認する。ゲーム固有の条件は [SceneChecks.h](Scenes/SceneChecks.h) にまとめている。

## 時間の調整

[RunScene.cpp](Scenes/RunScene.cpp) の `PulseCooldownSec` は発動から再使用までの秒数（5 秒）、`PulseDurationSec` は磁石と無敵の持続時間（1.5 秒）、`HitProtectionSec` は被弾後の無敵時間（1.3 秒）。磁石はゲージが 100% になると再使用できる。ポーズ中は制限時間と各タイマーが止まる。

制限時間は [RunScene.h](Scenes/RunScene.h)、固定カメラの既定位置は RunScene.cpp で設定する。
モデル・地形・効果音・フォントは [ToyKit 標準アセット](../../doc/toykit/standard-assets.md) を参照する。キャラクター設定とシーンは Star Relay 専用。
