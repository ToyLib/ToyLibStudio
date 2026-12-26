# ToyLib Studio マニュアル

初回は 1 から始めます。2 と 3 は独立した教材です。分からない関数があれば 4 で調べ、制作中の章へ戻ってください。

| 入口 | 最初の操作 | 目標 |
|---|---|---|
| 1. [環境構築](setup/README.md) | OS を選んでビルド | [ランチャー](setup/launcher.md)から `StarRelayRaw` を起動 |
| 2. [ToyLib RAW](toylib/README.md) | C++ で白い四角を動かす | ルールを実装し 3D へ進む |
| 3. [ToyKit Gear](toykit/README.md) | [MyGame を生成](toykit/starter.md) | ステージとクリア条件を変更 |
| 4. [API リファレンス](reference/README.md) | ライブラリと目的を選択 | 呼び出し方、寿命、宣言を確認 |

## 同じゲームを作り比べる

[Star Relay の3版を比較する](examples/star-relay.md) では、星を動かし、9個目を追加して、師匠が登場するまでを追います。環境構築が終われば、RAW と Gear のどちらからでも試せます。

## さらに学ぶ

- [ToyGen](toygen/README.md) で AI に仕様とテスト条件を伝える。
- [作品集](examples/README.md) で同じルールの異なる実装を比較する。
- [開発者向け資料](development/README.md) で設計判断と性能計測をたどる。
- [起動できないとき](setup/troubleshooting.md) は、ビルドと起動のどちらで止まったかを確認する。
