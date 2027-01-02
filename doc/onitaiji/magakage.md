# 禍影・桃太郎の専用技

鬼ヶ島の `IslandAltarFinalBattle` で使う。通常の剣撃と交互に、表の上から順に詠唱する。追跡が1.7秒を超えた場合は剣撃を飛ばす。発射前に禍影の色が変わり、HUD に技名と回避方法が出る。

| Action | 技 | 予告 | 効果 |
| --- | --- | --- | --- |
| `OniTaiji.BlackFireball` | 黒炎弾 | 1.1秒 | 詠唱開始時の位置へ直進。22ダメージ |
| `OniTaiji.ShadowDrain` | 吸命 | 1.3秒 | 緑の扇状三方向弾。1発12ダメージ、命中ごとに禍影のHPを12回復 |
| `OniTaiji.ShadowEcho` | 残響 | 1.1秒 | 詠唱時の位置に0.4秒間隔で青い弾を3発。1発9ダメージ |
| `OniTaiji.ShadowCurse` | 呪印 | 1.6秒 | 周囲から外へ12方向に放つ。1発14ダメージ。桃太郎に命中すると草原の桃の再使用待ちを最低4秒にする |

- 順序は `KitGear/StateGraphs/MagakageBoss.json の Battle.actionBindings`、弾速と威力は `KitGear/Projectiles`、見た目は `KitGear/Particles` の各技の定義で調整する。
- `src/MagakageActions.h` が予告色・音・弾道・吸命を担当する。照準、詠唱、発射時刻、弾の寿命は [Cast](../toykit/cast.md) が管理し、時間は `KitGear/Characters/MagakageBoss.json` で調整する。呪印の被弾処理は鬼ヶ島のシーン側が担当する。
- `OniTaijiEventSmoke GL --battle-arts` と `--battle-arts-evade` は専用技一巡中のHPを補い、呪印を受ける位置に操作キャラクターを置いて、予告、発射数、吸命、封印と解除を検証する。

## 分身戦

- `IslandAltarFinalBattle` では禍影のHPが半分を下回らないようにし、半分に達したときに `OniTaiji.ShadowSplit` を通知する。
- `IslandAltarFinalClones` では本体が退場し、倒れた三獣が復帰する。紫の輪郭の分身が3体現れ、剣撃で攻める。残数は出現グループの討伐目標から取得する。
- `IslandAltarFinalReturn` では本体が最大HPの半分で復帰する。吸命でHPが戻っても二度目の分身は発生しない。
- 分身の能力は `KitGear/Characters/MagakageClone.json`、接近と攻撃の間隔は `KitGear/StateGraphs/MagakageClone.json` で調整する。

## 決戦前後の演出

[鬼ヶ島の演出データ](../../Game/OniTaiji/KitGear/Scenes/Onigashima/Direction.json) の CoreExpose から CoreOffer で核、羅刹丸の魂、左手の印と師匠の動きを調整します。手の寄りは手のひら、引きは桃太郎の位置、申し出は二人の中点を基準にします。会話の開始は Phases.json が管理します。

MercyRaise が終わると「刀を納める」の入力を待ちます。決定ボタンを離して押し直すまで進みません。L2 を押している間は決定しても納刀しません。
MercyRelease の二番目のショットは影が消えた瞬間の手の位置を使います。FarewellGift の Receive で、きびだんごを一つ消費します。
帰村フラグは FarewellHome の開始時に立て、暗転と場面転換は KitScenario/Phase に任せます。

`OniTaijiEventSmoke GL --island-cuts` は演出データの保存・再読込、印の暴走から選択への直接開始、受け渡し中の再開始と消費数を確認します。`--mercy` では最終戦から選択、受容、別れ、帰村を経てタイトルまで進みます。

通常の `--dawn` と `--coast-combat` は作品の最大 HP と遷移率をそのまま使い、実行中の値と照合する。専用技の再現用に `--battle-arts` と `--battle-arts-evade` だけはテスト用コピーで最大 HP を 1200、遷移率を 50% に固定する。境界だけを確認する場合は `--battle-boundaries` を使う。
