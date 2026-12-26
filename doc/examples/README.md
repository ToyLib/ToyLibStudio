# 作品別の資料

[ドキュメント総合目次](../README.md)

[ランチャーで対象を選択](../setup/launcher.md)してから起動します。以下の ID は表示名と異なる場合があります。

## 同じゲームを三つの方法で作る

StarRelayRaw、StarRelay、StarRelayGear を選択します。[StarRelay の制作手順](../../Game/StarRelay/README.md#最初に変更するところ) では、C++ で星の位置と師匠の注視時間を調整します。最初に勝敗条件を読み、次に「誰が星を消すか」「いつ時計を止めるか」を追うと、ゲームのルールとライブラリの役割を分けて読めます。

| 調べたいこと | 入口 | 着目点 |
|---|---|---|
| 2D での入力と時間 | [Catch Bar](../toylib/first-game.md) | 自分で Sandbox にコピーする教材 |
| 自分で更新順を決める | [StarRelayRaw](../../Game/StarRelayRaw/README.md) | [Round](../../Game/StarRelayRaw/Round.h) と [画面更新](../../Game/StarRelayRaw/GameApp.cpp) |
| ToyKit の C++ API で制作する | [StarRelay](../../Game/StarRelay/README.md) | [シーン定義](../../Game/StarRelay/Scenes/RunScene.cpp) と [起動](../../Game/StarRelay/GameApp.cpp) |
| Gear で配置と行動を編集する | [StarRelayGear](../../Game/StarRelayGear/README.md) | [Layout](../../Game/StarRelayGear/KitGear/Scenes/Run/Layout.json) と [Toby の入力](../../Game/StarRelayGear/KitGear/Scripts/Behaviors/Courier.lua) |
| 大量の粒子を扱う | [FirstLight](../../Game/FirstLight/FirstLight.cpp) | CPU と GPU の描画切り替え。[計測結果](../development/roadmap/firstlight-performance.md) |

## シミュレーションを操作する

- [Fermat](fermat.md)
- [Spiral Galaxy](spiral-galaxy.md)
- [Solar System](solar-system.md)

## ゲームの遊び方と仕様を調べる

[Block Cascade](../../Game/BlockCascade/README.md) · [Orb Hop](../../Game/OrbHop/README.md) · [Sand Cascade](../../Game/SandCascade/README.md) · [Vector Wing](../../Game/VectorWing/README.md)

## Oni Taiji の実装を調べる

[キャラクター JSON の読み込み・生成・配置](onitaiji-character-loading.md) · [プレイヤーの構成](onitaiji-player.md) · [NPC の行動](onitaiji-npc.md)
