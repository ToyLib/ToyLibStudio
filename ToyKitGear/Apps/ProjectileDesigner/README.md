# Projectile Designer

ランチャーの **Projectile Designer** で Game を OniTaiji、Open を **OrbitVolley** にして **Play / Restart** を押す。8 発の火球が回転し、順次散開して一時停止した後、オレンジの目印を追尾する。Loop で繰り返し、Target で目標を移動する。プレビューの目標は軌道確認用で、命中・ダメージはゲーム内で確認する。

## 調整と保存

- Particle は Particle Designer で作った粒子の ID。飛翔体の見た目と飛び方の組み合わせを KitGear/Projectiles/名前.json に保存する。
- Single は単発。Charge は発射前の待ち時間、Lifetime は発射後の秒数。Homing が 0 の場合は追尾しない。
- Barrage で Ring、Fan、Spiral を選ぶ。Count は発射数、Radius は配置半径、Start angle と Arc は開始角と広がり。Orbit が 0 の場合は静止配置から発射する。Interval が 0 なら一斉に、それ以外は番号順に離脱する。Radial release で外向きに飛び、オフなら接線方向に飛ぶ。周回中も寿命が減る。
- 変更後は **Play / Restart** で反映する。別名保存には未使用の Name を入力する。編集中の設定を破棄して開き直すには Discard changes を使う。
- Toby は生成時に [FireBall.json](../../../Game/OniTaiji/KitGear/Projectiles/FireBall.json) を読む。[OrbitVolley.json](../../../Game/OniTaiji/KitGear/Projectiles/OrbitVolley.json) は独立したサンプル。Toby の発射を変える場合は FireBall を開いて編集し、保存後にゲームを起動し直す。

## Behavior

各欄に Lua の関数を記述する。ソースは設定ファイルに保存される。時間の単位は秒。

- Group Behavior の onTick(t, dt) は一群で一度だけ呼ばれ、Orbit または Release を返す。最初の Release が離脱開始時刻を決める。Lua が指定されている間は Orbit 秒数より Lua の判断が優先される。
- Individual Behavior の onTick(t, dt, locked) は各弾が離脱した次の更新から始まる。t は個別飛行の開始からの時間。Straight は直進、Stop は停止、Home は発射時の対象をロックしている間だけ追尾する。対象が外れたときは直進する。

```lua
function onTick(t, dt, locked)
  if t < 0.35 then return "Straight" end
  if t < 0.55 then return "Stop" end
  return "Home"
end
```

C++ では Projectile::StartMotion の第 4 引数と GroupBehavior の第 3 引数に ProjectileBehavior を渡せる。各関数は FlightContext を受け取り、Lua と同じ Action 名を返す。ProjectileGroup::Update の後に各弾の UpdateMotion を一度呼ぶ。
