# 1　MyGame を作る

[Studio 目次](README.md) · [テンプレートの原本](../../ToyKit/Templates/Starter)

[ランチャーを起動](../setup/launcher.md)できる状態で、いったん終了します。以下は保存・共有する作品を `Game/MyGame` に作る例です。すでに同名のフォルダがあれば別の ID を選び、以降も読み替えます。

```sh
cmake -DID=MyGame -P cmake/NewGame.cmake
```

個人用なら代わりに `cmake -DID=MyGame -DSANDBOX=ON -P cmake/NewGame.cmake` を実行します。保存先は `Sandbox/MyGame` です。両方に同じ ID は作れません。ID は大文字の英字で始め、英数字と連続しないアンダースコアを使います。

## 一覧に追加する

1. ランチャーの「ゲーム」一覧で MyGame にチェックを入れます。生成コマンドだけでは作品は選択されません。
2. ランチャーを終了し、[OS 別の再ビルドと起動](../setup/launcher.md) を行います。
3. 最初は動かず、残り 15 秒が減らないことを確認します。次に移動してそのまま待ち、TIME UP から再挑戦します。

矢印キーか左スティックで移動すると計時が始まります。15 秒以内に師匠へ近づき、画面に表示された決定ボタンを押すとクリアです。結果画面から再挑戦できます。

## 変更する場所

| Game/MyGame 内のファイル | 役割 |
|---|---|
| Entry.h | 表示名 DisplayName と、GameApplication の第3引数で指定する `toy::kit::StudioPaths::Mount` |
| GameApp.cpp | シーン登録、開始シーン、ポーズメニュー |
| Scenes/RunScene.h | 制限時間、クリア条件、カメラ、HUD への値の設定 |
| Studio/Scenes/Run/Layout.json | 地形、範囲、Player と Master の配置。F10 の Layout で変更 |
| Studio/Scenes/Run/Environment.json | 天候、時刻、照明 |
| Studio/Scenes/Run/Audio.json | 開始時の BGM 設定 |
| Studio/HUDs/Run.json | Goal の位置・フォント・色 |
| Studio/StateGraphs | Toby と Master の状態定義 |
| Studio/Characters | Toby、Master の定義。モデルとフォントは [ToyKit 標準アセット](standard-assets.md) を参照 |

最初の変更例として Layout で師匠を移動して保存し、シーンを再読み込みします。判定は NPC に追従します。RunScene の TimedRound に渡す秒数を変えたときは再ビルドします。

## ひな形の検証

BUILD_TESTING を有効にして StarterSmoke ターゲットをビルドし、ビルド先で実行します。Fixtures/StarterFixture に生成したシーンを使い、Studio のマウント、環境・音声・Player・HUD、待機中の残り時間、時間切れ時のメニュー表示を検査します。


[次へ　師匠を移動する](layout.md)
