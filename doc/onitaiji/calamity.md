# 鬼ヶ島の災い・第二形態

F9 で Onigashima の IslandAltarAwakened を選ぶと、残り HP が半分の状態で戦闘を開始する。変身演出から確認する場合は IslandAltarTransform を選ぶ。

## 攻撃と回避

| Lua アクション | 動作 | 回避方法 |
| --- | --- | --- |
| `OniTaiji.WingVolley` | 六翼連弾。開始時の標的位置に向け、上段から左右一対ずつ三回発射する | 最初に狙われた地点から離れる。弾は追尾しない |
| `OniTaiji.CoreBeam` | 紅蓮砲。胸の核が脈動し、約1.9秒後に細い赤線に沿って発射する | 予告中に射線の横へ移動する |
| `ToyKit.Melee` | 標的が近い場合は鉤爪で追撃する | 鉤爪の届く範囲から離れる |

攻撃中は無敵。各攻撃の後に反撃でき、紅蓮砲の後は通常より0.8秒長く隙ができる。

## 調整と確認

- 攻撃順は `KitGear/Scripts/Behaviors/Calamity_Battle.lua`、待ち時間と近接距離は `KitGear/StateGraphs/CalamityAwakened.json` で調整する。
- 六翼連弾は `KitGear/Projectiles/WingShard.json` で弾速と一発の威力を調整する。
- 紅蓮砲は `KitGear/Characters/CalamityAwakened.json` の beam とクリップ6の攻撃判定を使う。発射時刻を変更したら `src/CalamityActions.h` の発動タイミングとモデルの Ray の拡大時刻も合わせる。
- モデルの再生成はリポジトリ直下で `blender -b -P doc/onitaiji/art/build_island_calamity.py -- --awakened` を実行する。
- `OniTaijiEventSmoke GL --dawn` は射線上に残る場合、`--coast-combat` は横へ移動する場合の HP 変化を検証する。両方で六発の生成、予告表示と紅蓮砲の攻撃判定の発生を確認する。命中通知は桃太郎を対象とするものだけを数え、仲間の位置にかかわらず回避を判定する。
