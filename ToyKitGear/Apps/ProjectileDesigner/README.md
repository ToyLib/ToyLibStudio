# Projectile Designer

ランチャーの **Asset Designer** で **OniTaiji → 飛翔体 → OrbitVolley.json** を選び、 **Play / Restart** を押す。8 発の火球が回転し、順次散開して一時停止した後、オレンジの目印を追尾する。Loop で繰り返し、Target で目標を移動する。プレビューの目標は軌道確認用。命中演出は下記のボタンで試し、実際の衝突とダメージはゲーム内で確認する。

## 調整と保存

- Particle は Particle Designer で作った粒子の ID。飛翔体の見た目と飛び方の組み合わせを Projectiles の保存先（既定は `KitGear/Projectiles/名前.json`）に保存する。Gear Config では JSON と Lua のフォルダーを個別に設定できる。
- Single は単発。Charge は発射前の待ち時間、Lifetime は発射後の秒数。Homing が 0 の場合は追尾しない。
- Barrage で Ring、Fan、Spiral を選ぶ。Count は発射数、Radius は配置半径、Start angle と Arc は開始角と広がり。Orbit が 0 の場合は静止配置から発射する。Interval が 0 なら一斉に、それ以外は番号順に離脱する。Radial release で外向きに飛び、オフなら接線方向に飛ぶ。周回中も寿命が減る。
- 変更後は **Play / Restart** で反映する。別名保存には未使用の Name を入力する。既存の Lua は新しい名前に Individual または Group を付けて複製する。元の Lua を共有する場合だけ「元の Lua ファイルを共有」を選ぶ。共有中の変更は参照元にも反映される。編集中の設定を破棄して開き直すには 左の「再読込」を使う。
- Character Designer で桃太郎の `ToyKit.FireProjectile` を開き、「飛翔体ID」から単発の [FireBall](../../../Game/OniTaiji/KitGear/Projectiles/FireBall.json) または連射の [OrbitVolley](../../../Game/OniTaiji/KitGear/Projectiles/OrbitVolley.json) を選ぶ。変更後は保存してゲームを起動し直す。

## 命中時の設定

**命中処理を設定 → 命中時の設定** を開く。設定は飛翔体 JSON の `impact` に保存される。

- **判定ボックスの半辺** は弾の中心から各面までの距離。桃太郎の火球では 0.5 なので一辺は 1。最初の命中で判定と移動を止める。敵へのダメージは 1 発につき 6。ノックバックは発射者から引き継ぐか、無効にできる。
- **命中後に弾を残す時間** は弾本体がその場に残る秒数。**命中パーティクル** と **命中演出の長さ** は弾とは別に指定する。火球は 0.6 秒残り、Explosion を 0.35 秒表示する。
- **敵への命中音** は `ToyKit/SE/Hit.wav` などのパスで指定する。空欄なら無音。Character Designer で技にダメージや命中音を指定した場合、その項目だけ技の値を優先する。
- **敵への命中を試す** と **壁への命中を試す** は、再生中なら先頭の弾の位置、停止中なら発射の中心で演出を再生する。壁では命中音が鳴らない。どちらも実際のダメージは発生しない。

## Heal から螺旋の弾幕を作る

OniTaiji の [Heal.json](../../../Game/OniTaiji/KitGear/Projectiles/Heal.json) を開き、**Play / Restart** を押す。**Caster** を動かすと周回の中心が追従する。**Count** を 1 から 4 に変えて再生すると、4 個の光が等間隔で降りる。元の回復演出を残す場合は別名で保存する。

**Start height** は発動者の足元からの高さ、**Radius** は周回半径。開始角 90 度で +Z 側から始まる。[HealSpiral.lua](../../../Game/OniTaiji/KitGear/Scripts/Projectiles/HealSpiral.lua) の `return "Orbit", -480, -2.5` は毎秒 −480 度の回転と毎秒 2.5 の下降を指定する。第 2・第 3 戻り値を省略すると直前の速度を保つ。初期の角速度は Speed と Radius から決まり、上下速度は 0。Release 後は通常の飛行に切り替わる。

桃太郎の回復演出は衝突判定を持たない。粒子を増やしても HP 回復は詠唱の発動時に一度だけ行われる。

## 外部 Lua の編集

**Individual Behavior** と **Group Behavior** から既存の Lua ファイルを選ぶ。**New Lua...** でひな形を作成し、**Built-in** で参照を外す。弾幕の Count は 1〜4096 発。粒子と弾数によって描画負荷が変わる。

**Play / Restart** は編集中の Lua をそのまま実行する。**Save** は Lua を ProjectileScripts の保存先（既定は `KitGear/Scripts/Projectiles/`）に保存し、JSON には `individualScript` と `groupScript` のファイル名だけを記録する。同じファイルを参照する設定には変更が共有される。別の挙動に分けるには **Lua file** に未使用の名前を指定する。JSON の Name だけを変えても Lua の参照は変わらない。

Lua は `onTick(self, ctx)` を持つテーブルを返す。C++ の `FlightContext` と同じ `elapsed`（経過秒）、`dt`（更新秒）、`hasTarget`（初期対象のロック継続）を読める。グループは独自の対象を持たず、`hasTarget` は false。

- [OrbitRelease.lua](../../../Game/OniTaiji/KitGear/Scripts/Projectiles/OrbitRelease.lua) は一群につき各更新で一度だけ呼ばれる。Orbit を返す間は周回し、最初の Release から Interval に従って順次離脱する。スクリプトを指定した場合、離脱の開始時刻は Lua が決める。
- [VolleyHome.lua](../../../Game/OniTaiji/KitGear/Scripts/Projectiles/VolleyHome.lua) は各弾が離脱した次の更新から始まる。単発では溜めが終わってから始まる。Straight は直進、Stop は停止、Home は初期対象をロックしている間だけ追尾する。対象が外れたときは直進する。

```lua
local VolleyHome = {}

function VolleyHome:onTick(ctx)
    if ctx.elapsed < 0.35 then return "Straight" end
    if ctx.elapsed < 0.55 then return "Stop" end
    return "Home"
end

return VolleyHome
```

C++ では Projectile::StartMotion の第 4 引数と GroupBehavior の第 3 引数に ProjectileBehavior を渡せる。各関数は FlightContext を受け取り、Lua と同じ Action 名を返す。ProjectileGroup::Update の後に各弾の UpdateMotion を一度呼ぶ。
