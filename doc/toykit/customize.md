# 4　15 秒のルールを変える

[ToyKit Gear 目次](README.md) · [RunScene の原本](../../ToyKit/Templates/Starter/Scenes/RunScene.h.in)

編集するのは **自分の作品の Scenes/RunScene.h** です。テンプレートを編集しても生成済みのゲームは変わりません。

## クリアと失敗を作り分ける

1. `TimedRound round{15.f}` の 15 を 5 に変更し、[再ビルド](../setup/launcher.md)します。待機中に時計が進まず、動き出すと 5 秒から減ることを確認します。HUD の秒数は `Remaining()` から取るため追記は不要です。
2. `RegisterNPCInteraction` の `.radius = 3.f` を 1.5 にします。距離が短くなる分だけ NPC に近づく必要があります。再ビルド後、届く距離と届かない距離を試します。
3. 遊びやすい値に戻し、スタート直後、時間切れ直前、クリア後の再挑戦で確認します。

## どこに何を書くか

| 処理 | 変更点 | 失敗したら |
|---|---|---|
| ValidateLayout | 必須 NPC の検査 | NPC の定義と配置の両方を見る |
| SpawnCharacters | Player の生成、カメラ、NPC への操作 | カメラの注視点と NPC の位置を比べる |
| DefineUI | Goal の表示内容 | HUD の部品 ID と BindText の引数を一致させる |
| Update | 移動検知、時間更新、失敗 | 終了後にも ShowResult を呼び続けていないか確認 |

## 2 シーン目へ

[GameApp.cpp](../../ToyKit/Templates/Starter/GameApp.cpp.in) の ConfigureGame が Run を登録し、開始 ID を返します。[Signal Tap](signal-tap.md) のプレイと結果の切り替えを先に試してから、[シーン構成](architecture.md) と [Game Flow Designer](designers/flow.md) を参照してください。キャラクターの行動を分けるときは [Behavior](../reference/toykit/03-kit-behavior.md)、発生した出来事を知らせるときは [Signal](../reference/toykit/04-kit-signal.md) を使います。
