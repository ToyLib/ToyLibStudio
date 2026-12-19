# OniTaiji の Player を実装する

## Toby を生成する

[FieldSceneBase](../../Game/OniTaiji/Scenes/FieldSceneBase.cpp) はレイアウトから [Toby](../../Game/OniTaiji/Studio/Characters/Toby.json) を生成する。キャラクター定義にはモーション、使用可能な Action、参照する StateGraph の ID を保存する。状態と遷移は [Player.json](../../Game/OniTaiji/Studio/StateGraphs/Player.json) で編集する。

[RegisterPlayer](../../Game/OniTaiji/Actors/OnitaijiPlayer.cpp) がゲーム側の Behavior、Action、遷移条件を登録する。生成時の bind で個体ごとに PlayerCombat を一つ作る。FieldSceneBase は弱参照を通して MP と待ち時間を HUD に反映し、HP は Character から読む。

## 入力から Action を選ぶ

Field と Battle はどちらも C++ の Behavior で、[RequestPlayerActions](../../Game/OniTaiji/Actors/PlayerActions.h) を共有する。片方の操作だけ変える場合は、その Behavior の Input を変更する。

| 入力 | 要求する Action |
| --- | --- |
| 移動、A | ToyKit.Move、ToyKit.Jump |
| L1 / R1、B 単独 | OniTaiji.SelectTarget、OniTaiji.Release |
| L2 + X | OniTaiji.Heal |
| L2 + B | OniTaiji.Slash |
| L2 + Y | OniTaiji.Fire |

技の同時押しは回復、剣、火球の順に一つを選ぶ。剣と火球は標的が必要。ロックすると Battle、解除すると Field に移る。技の開始に伴う自動ロックで自身の攻撃を中断しないよう、継続技が終了するまでこの遷移を待つ。会話中は Dialogue に入り、終了時に直前の状態に戻る。死亡時は履歴を破棄して Dead に入る。

## 一撃の流れ

1. ActionController が使用可否と他の Action との競合を検査する。Technique が PlayerCombat に技の開始を依頼する。
2. [PlayerCombat.lua](../../Game/OniTaiji/Assets/Scripts/PlayerCombat.lua) の設定から技を準備し、Character の攻撃モーションが開始できた時だけ MP とクールダウンを確定する。
3. CharacterCombat が攻撃判定の期間を管理する。回復と火球は対応するクリップの発動通知を一度だけ受け取り、常駐処理の更新で実行する。[PlayerEffects.lua](../../Game/OniTaiji/Assets/Scripts/PlayerEffects.lua) が効果音や弾の設定を返す。
4. 被弾、死亡、状態離脱で技が中断されたら未発動の予約を消す。発射済みの弾は PlayerCombat が所有し、状態をまたいで更新する。ゲームの一時停止中は常駐処理も停止する。

## 動作確認

通常構成で OniTaiji と StarRelay をビルド対象に含める。ローカルで Game/ActiveGames.txt を使う場合は両方の ID を一行ずつ書く。

```sh
cmake --build build --target GameApp GameplaySmoke GenerateOniTaijiAPI
(cd build && ./GameplaySmoke GL)
python3 tests/Smoke/character_workflow.py build/GameplaySmoke GL
```

GL を VK に変更すると Vulkan で同じ手順を確認できる。保存テストは一時コピーを使う。
