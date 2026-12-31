# ActionRPG テンプレート

リポジトリのルートから次のコマンドで Game/MyAdventure を作成します。既存プロジェクトの上書きは拒否されます。

```sh
cmake -DID=MyAdventure -DTEMPLATE=ActionRPG -P cmake/NewGame.cmake
```

ランチャーで作品を選び、再ビルドします。Run シーンでは敵が2体出現します。3単位以内で B を押すと1体に15ダメージを与えます。全滅後に NPC に近づいて A で報告するとクリアです。敵の配置と出現方式は Layout と Phases、HP は Characters、攻撃間隔と目標は Scenes/RunScene.h にあります。

[ActionRPGSession](../../../ToyKit/include/KitTemplate/ActionRPGSession.h) の型引数は作品の進行型です。Start にカタログを渡し、RegisterField で所持品と進行を共有するシーンを登録します。タイトル ID を指定した場合はタイトルの準備完了時に初期化します。OniTaiji は StoryProgress、生成例は QuestProgress を使います。

テスト用プロジェクトは CMake の ActionRPGSmoke ターゲットが Fixtures に生成します。
