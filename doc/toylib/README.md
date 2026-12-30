# ToyLib RAW でゲームを作る

[総合目次](../README.md) · [環境構築](../setup/README.md) · [ToyLib API](../reference/toylib/README.md)

C++ の関数とクラスが読めれば始められます。RAW ではゲームの進行を自分で書き、描画や入力は ToyLib に任せます。KitGear の設定ファイルは使いません。

| 順番 | 教材 | 確認できること |
|---|---|---|
| 1 | [Catch Bar を起動する](first-game.md) | 自作ゲームを追加し、白い棒を動かす |
| 2 | [1 フレームの流れ](rules.md) | 得点、当たり判定、時間切れ、再挑戦 |
| 3 | [Star Relay を改造する](world.md) | 3D、音、アニメーション、メニュー |

初めは [完成版の Entry.h](CatchBar/Entry.h) を動かし、数値を一つずつ変えます。各章でコードに戻れるようにしてあります。

## UI のフォント

ToyLib 単体で `ChoiceListActor`、`ConfirmDialogActor`、`MessageBoxActor` を作るときは、各 `Desc` の `font` に読み込み済みフォントを渡すか、`defaultFontPath` にマウント済みの論理パスを指定します。両方指定した場合は `font` が優先されます。両方空の場合はフォントを読み込みません。ToyKit の標準メニューや `IScene::CreateHudMessageBox` は ToyKit 側で標準フォントを指定します。
