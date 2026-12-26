# 作品別の資料

[ドキュメント総合目次](../README.md)

[ランチャーで対象を選択](../setup/launcher.md)してから起動します。以下の ID は表示名と異なる場合があります。

## 同じゲームを三つの方法で作る

[Star Relay の比較実習](star-relay.md) で3作品を起動し、同じ星を動かしてから9個目を追加します。最後に磁石の再使用時間を変え、ToyKit 版と Gear 版の共通部分を確かめます。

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
