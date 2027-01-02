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

- 攻撃順（Battle の cast1、cast2）、待ち時間と近接距離は `KitGear/StateGraphs/CalamityAwakened.json` で調整する。
- 六翼連弾は `KitGear/Projectiles/WingShard.json` で弾速と一発の威力を調整する。
- 紅蓮砲は `KitGear/Characters/CalamityAwakened.json` の beam とクリップ6の攻撃判定を使う。両技の発射時刻は同ファイルの [Cast](../toykit/cast.md) で調整する。紅蓮砲の判定区間とモデルの Ray の拡大時刻も合わせる。
- モデルの再生成はリポジトリ直下で `blender -b -P doc/onitaiji/art/build_island_calamity.py -- --awakened` を実行する。
- `OniTaijiEventSmoke GL --battle-arts` は射線上に残る場合、`--battle-arts-evade` は横へ移動する場合の HP 変化を検証する。両方で六発の生成、予告表示と紅蓮砲の攻撃判定の発生を確認する。命中通知は桃太郎を対象とするものだけを数え、仲間の位置にかかわらず回避を判定する。

## 上陸から降下までの演出

祭壇でお爺さんを見つけてから師匠と対峙するまでは、シナリオ AltarCaptive、AltarReveal、AltarConfrontation を順に再生する。各セリフは決定操作で進む。

フィールド共通の `Dialogue()->Caption()` は自動送りのセリフやナレーションを返す。演出の字幕はそのまま渡す。目標欄に含める掛け声は話者名「本文」の形式で記述し、同じ行に地名や操作案内を含める場合は全角スペースで区切る。セリフとナレーションは通常会話と同じ `DialogueBox` に、地名や操作案内は目標欄に表示する。

鬼ヶ島の Direction.json で Landing（舟と浜）、GateOpening（鬼門の印）、Rupture（縄と封印）、Descent（封印）を各配置からの相対座標で指定する。Rupture の第2ショットは揺れと災いの上昇に合わせて補正し、同じ視点を Descent に引き継ぐ。桃の使用、師匠との会話・戦闘、縄をほどく操作はフェーズ側で進行を待つ。

通常の `--dawn` と `--coast-combat` は作品の最大 HP と遷移率をそのまま使い、実行中の値と照合する。専用技の再現用に `--battle-arts` と `--battle-arts-evade` だけはテスト用コピーで最大 HP を 1200、遷移率を 50% に固定する。境界だけを確認する場合は `--battle-boundaries` を使う。
