# 禍影・桃太郎の専用技

鬼ヶ島の `IslandAltarFinalBattle` で使う。通常の剣撃と交互に、表の上から順に詠唱する。追跡が1.7秒を超えた場合は剣撃を飛ばす。発射前に禍影の色が変わり、HUD に技名と回避方法が出る。

| Action | 技 | 予告 | 効果 |
| --- | --- | --- | --- |
| `OniTaiji.BlackFireball` | 黒炎弾 | 1.1秒 | 詠唱開始時の位置へ直進。22ダメージ |
| `OniTaiji.ShadowDrain` | 吸命 | 1.3秒 | 緑の扇状三方向弾。1発12ダメージ、命中ごとに禍影のHPを12回復 |
| `OniTaiji.ShadowEcho` | 残響 | 1.1秒 | 詠唱時の位置に0.4秒間隔で青い弾を3発。1発9ダメージ |
| `OniTaiji.ShadowCurse` | 呪印 | 1.6秒 | 周囲から外へ12方向に放つ。1発14ダメージ。桃太郎に命中すると草原の桃の再使用待ちを最低4秒にする |

- 順序は `KitGear/Scripts/Behaviors/Magakage_Battle.lua`、弾速と威力は `KitGear/Projectiles`、見た目は `KitGear/Particles` の各技の定義で調整する。
- `src/MagakageActions.h` が各技の照準、詠唱、発射、弾の寿命を管理する。呪印の被弾処理は鬼ヶ島のシーン側が担当する。
- `OniTaijiEventSmoke GL --dawn` と `--coast-combat` は専用技一巡中のHPを補い、呪印を受ける位置に操作キャラクターを置いて、予告、発射数、吸命、封印と解除を検証する。
