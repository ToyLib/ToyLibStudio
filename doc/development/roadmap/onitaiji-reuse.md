# OniTaiji から ToyKit へ共通機能を移す計画

新作で独自の攻撃を一つ追加するときに、移動やロックオンまで書き直さずに済むようにする。HUD と会話も、ゲーム側が必要な部品だけ選んで使える形にする。

基準は main の `b6889e42`。未着手の項目に記載した型名は仮称。時計・水面・鏡はテスト用途のため、共通化も修正も行わない。

## 進め方

各段階で ToyKit の実装、OniTaiji での利用、回帰テスト、利用例の更新をまとめてレビューする。既存の生成方法と JSON は維持する。新機能を使わないシーンの挙動は変えない。

最初は独立して移せる HUD に着手する。次に標準操作と会話を個別に移し、両者の入力優先順位を確認してからプレイヤーの所有を移す。

### 1. HUD 部品を切り出す

- [x] [Field.json](../../../Game/OniTaiji/KitGear/HUDs/Field.json) のゲージとパネルを KitUI/HUD に移す。テキストは会話ヒントで試す。既存の HudBindings とスロット ID を使う。
- [x] 配置、表示切り替え、割合計算を部品に持たせる。HP 警告色、魔法の準備表示、フォント指定はゲーム側に残す。
- [x] StudioTests で最大値 0、空ゲージ、非表示中の値変更、配置の再適用、Actor 破棄後の通知抑止と同じ ID の再登録を検証する。利用例は [UI 利用ガイド](../../toykit/ui.md) を参照。
- [ ] 実機で HUD エディタの再配置とシーン再入場後の描画を目視確認する。

### 2. 標準プレイヤー操作を部分的に使えるようにする

- [x] [標準操作](../../../ToyKit/src/KitCharacter/Control/Player.cpp) と [独自操作](../../../Game/OniTaiji/src/Momotaro.cpp) の差をテストに記録する。特に標準の Cancel はロック解除、OniTaiji の L2＋East は攻撃になる。
- [x] 初期姿勢、移動アニメーション、ターゲット操作を個別に呼べるようにする。既存の CreatePlayer の既定動作と Behavior 全体の差し替えを維持する。
- [x] OniTaiji で魔法と近接攻撃の入力、発動予約、死亡時の予約取消をゲーム側に残す。ヒットストップ中の解除と、発動前に倒れた場合に魔法が出ないことを確認する。

[独自技の追加例](../../examples/onitaiji-character-loading.md) と [OniTaijiTests](../../../tests/Game/OniTaijiTests.cpp) を参照。入力と発動予約のテストでは描画を伴わない代替の本体と入力を使用する。

### 3. 会話の開始から終了までをまとめる

- [x] [FieldScene](../../../Game/OniTaiji/src/Field/FieldScene.cpp) と [PrologueScene](../../../Game/OniTaiji/src/StoryScene.cpp) に共通する ScenarioPlayer、DialogueShot、環境制御の接続を KitScenario に移す。
- [x] 登場人物、選択肢の有無、開始タイミング、終了シグナルの解釈、失敗時の遷移先は呼び出し側に残す。
- [x] 自動開始と話しかけの両方で、カメラ復帰後に終了処理が一度だけ走ることを確認する。登場人物の欠落、読み込み失敗、途中退出でもカメラや停止状態が残らないようにする。

[会話の利用例](../../reference/toykit/07-kit-scenario.md) と [SceneTests](../../../tests/ToyKit/SceneTests.cpp) を参照。描画用のメッセージボックスをテスト用の表示先に差し替え、シナリオ、会話カメラ、UIStack を組み合わせて検証する。

### 4. インタラクションとプレイヤー管理を順に移す

- [x] まず師匠との会話で、距離・対象の有効性・ゲーム固有条件をヒント表示と決定入力で共有する。候補が複数なら距離順、同距離なら登録順で選ぶ。会話開始に使った決定入力 でジャンプしないことを確認する。
- [x] 次に [SceneCharacters](../../../ToyKit/src/KitScene/SceneCharacters.cpp) に Agent の所有を任せる方法を追加する。既存の SetCharacterPlayer は非所有のまま維持する。移行したシーンから手動の更新と入力転送を同時に外す。
- [x] [IScene::Tick](../../../ToyKit/include/KitScene/IScene.h) の更新順を確認し、プレイヤーを NPC・仲間・敵より先に一度だけ更新する。ポーズ中の入力遮断、生成失敗、Field と Snow の往復、死亡後の再入場を検証する。

[フィールドでの利用例](../../toykit/field.md) と [SceneTests](../../../tests/ToyKit/SceneTests.cpp) を参照。往復と再入場はテスト用のシーンと Agent で検証する。

### 5. 飛翔体と小さな共通処理を個別に評価する

- [x] [FireBall](../../../Game/OniTaiji/KitGear/Projectiles/FireBall.json) の直進・追尾・発射待ちを KitWorld/Prefab で試す。対象変更時の直進、待機中の衝突無効、命中と寿命切れを確認する。爆発や効果音は飛翔体の impact で指定する。
- [x] Cooldown と ResourcePool は魔法で試し、消費失敗、回復上限、待ち時間の終了をテストする。魔法間での待ち時間共有は OniTaiji が決める。
- [x] Field と Snow の確認付き移動を一つの関数にまとめる。キャンセルでメニューに戻り、承認時だけ一度遷移することを確認する。移動先と文言は各シーンに残す。

[飛翔体](../../reference/toykit/02-kit-prefab.md)、[MP と待ち時間](../../reference/toykit/03-kit-behavior.md)、[確認付きメニュー](../../toykit/ui.md) に使用例を掲載。メニューはテスト用のダイアログでキャンセルと承認を確認する。

## 検証と完了条件

各段階で変更箇所に応じて tests の Studio、Character、Behavior、LockOn などにケースを加え、テスト有効のビルドで以下を実行する。

```sh
cmake --build build --target GameApp ToyLibTests ToyKitTests StudioTests GameTests
ctest --test-dir build --output-on-failure
```

最後に既存素材を使った最小シーンで、標準操作に独自アクションを一つ追加し、ゲージ一つと NPC 会話一つを組み込む。OniTaiji の FieldScene や PlayerHud に依存せず、移動処理、ゲージの描画計算、会話カメラの復帰処理を新作側にコピーせずに動けば完了とする。

### 描画環境を使う統合テスト

[GameplaySmoke](../../../tests/Smoke/GameplaySmoke.cpp) は ToyKit にリンクし、OniTaiji の既存素材から Momotaro と Master を生成する。独自技で MP を消費し、ゲージの割合、HUD の再配置、再入場、NPC 会話の開始・行送り・退出時のカメラ復元を検証する。飛翔体の衝突通知はテスト内で発行し、発射待ち・壁・敵・寿命切れの判定を確認する。

```sh
cmake --build build --target GameplaySmoke
(cd build && ./GameplaySmoke)
```

上記は macOS での例。描画ウィンドウを数フレーム開いて自動終了するため、通常の CTest には含めていない。HUD エディタでの目視確認は別途行う。

関連資料は [ToyKit 設計方針](../design/toykit.md)、[既存の機能候補と購読の寿命](toykit.md)、[フレーム処理順](../architecture/frame.md) を参照。
