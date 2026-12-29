# 3　Star Relay で 3D のルールを変える

[RAW 目次](README.md) · [操作表](../../Game/StarRelayRaw/README.md) · [完成版](../../Game/StarRelayRaw/GameApp.cpp)

矢印で移動し、25 秒以内に星を 8 個集めて中央の師匠に届けます。まず [StarRelayRaw を選択](../setup/launcher.md) して一度遊び、以下は一つずつ変えて再ビルドします。元の作品を残す場合は `Sandbox/RelayLab` に作品フォルダの中身をコピーし、C++ ファイルの名前空間 `game_entry::StarRelayRaw` を `game_entry::RelayLab` に、表示名を Relay Lab に変えてから選択します。

## 1　遠近感と地面

[InitGame](../../Game/StarRelayRaw/GameApp.cpp) の `Terrain/Field.glb` を探してください。モデルの描画と、物理ワールドに `Terrain().SetPolygons` で地形を渡す処理は別々です。`Ground(x,z,height)` は `HighestAt` で足元の Y を求め、指定した高さを足します。描画だけ追加しても Actor はその上に立てません。

ToyLib は Y が上、XZ が地面です。師匠の位置を注視点にした `LookAt` の `Vector3(0,26,-19)` の 26 を 36 に変え、見下ろす角度と床の見える範囲を比べます。カメラは生成後に `Activate` で選択します。[座標](../reference/toylib/13-utils.md) · [カメラ](../reference/toylib/04-camera.md)

## 2　走る、跳ぶ、止まる

`Reset` の重力加速度は −60、ジャンプ初速は 22 です。初速だけを 30 にして Z で跳びます。頂点までの時間と高さの両方が増えます。`UpdateRound` から呼ぶ `UpdateHero` では鉛直速度と移動状態からモーションを選んでいます。毎回同じクリップを先頭から再生すると歩行が進まないため、切り替わる箇所を探しましょう。

着地後にだけ足音が鳴るかも確認します。歩き続ける音は SoundComponent、星を取る瞬間の音は `PlaySE` です。[運動](../reference/toylib/08-movement.md) · [アニメーション](../reference/toylib/02-engine-runtime.md) · [音](../reference/toylib/10-audio.md)

## 3　星とトゲの判定

`Near` は両方の Y を 0 にして距離の二乗と半径の二乗を比較します。上下する星の拾いやすさが変わらない仕組みです。ジャンプでトゲを越えられる仕様にしたければ、トゲ用だけ高さも考慮します。

| 対象 | 条件 | 試す変更 |
|---|---|---|
| 星 | 半径 1.5 以内 | 3 に広げ、星が消える距離を比較 |
| トゲ | 半径 1.45 以内で Hit が成功 | [Round.h](../../Game/StarRelayRaw/Round.h) の penalty 加算を 3 から 1 に |
| 師匠 | 半径 3.5 以内で全回収 | 星が 7 個の段階で Z を押し、クリアしないことを確認 |

取得時は `DestroyActor` を依頼し、配列要素を nullptr に戻します。星を二度数えず、再挑戦で 8 個に戻るか確認します。[衝突・問い合わせ](../reference/toylib/09-physics.md)

## 4　仕上げ

V で磁石を発動し、[Round::Activate](../../Game/StarRelayRaw/Round.h) の pulse（効果時間）と cooldown（再使用までの時間）の違いを確認します。`PulseCooldownSec` を 5 から 3 に変えてみましょう。`RefreshHUD` のゲージも同じ定数を使うので、3 秒で満タンになります。光を添える場合は [Particle の設定](../reference/toylib/05-graphics.md) を使い、回収時に消える星とは別の Actor に付けると余韻が残ります。

Enter でポーズし、解除後に時計が進むこと、時間切れとクリアの両方から再挑戦できることを試します。メニューが入力を受け取る間の解除操作は `ProcessCapturedInput` です。

## 次に読む

[同じ星を Raw・ToyKit・Gear で動かす](../examples/star-relay.md) · [描画先とポスト処理](../reference/toylib/06-render.md) · [GPU 計算の実例](../../Game/FirstLight/FirstLight.cpp)

### ボーンに判定箱を追従させる

移動するトリガーの ColliderComponent に、ローカルの箱とワールド行列の取得処理を設定する。skin は同じ Actor 上の SkeletalMeshComponent で、判定を使う間は生存させる。

```cpp
weapon->SetIsTrigger(true);
weapon->GetBoundingVolume()->ComputeBoundingVolume(
    Vector3(-0.1f, 0, -0.1f), Vector3(0.1f, 2, 0.1f));
weapon->SetBoxWorldProvider([skin](Matrix4& world)
{
    return skin->BoneWorld("Kanabo", world);
});
```

取得処理は登録時、Actor の姿勢変更時、PhysWorld::Step の判定前に実行される。行列にはモデルと Actor の変換を含め、せん断を含めない。取得処理内で物理オブジェクトの追加・削除を行わない。取得失敗や軸の倍率がゼロの場合は判定を休止し、次回の更新で再試行する。SetBoxWorldProvider({}) で通常の Actor 追従に戻る。対象は箱の OBB とそのデバッグ表示で、地形ポリゴンには適用しない。
