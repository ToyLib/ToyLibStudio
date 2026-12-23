# ToyKit の機能候補

> TestRPG に関する記述は削除前の記録です。参照時はコミット `1b455977` の `Game/TestRPG` を使用してください。

[ToyKit API リファレンス目次](../../reference/toykit/README.md) · [飛翔体と弾幕の制御計画](projectile-behavior.md)

今の ToyKit で、シーンの遷移、Prefab の配置、行動の差し替え、ゲーム側への通知まで組み立てられます。次に埋めたいのは、購読やオブジェクトの寿命と、複数シーンで繰り返し書く初期化です。

| 優先 | 候補 | 現状と最初の範囲 |
|---|---|---|
| 対応済み | GameFlow の終了と遷移 | 明示終了、暗転を維持した予約の更新、新旧シーンを別フレームで切り替える処理を実装しました。 |
| 1 | 解除できる Signal 購読 | `Connect()` はコールバックを保持し続けます。発行元と購読側の寿命が異なる構成でも使えるよう、購読トークンで解除できるようにします。既存の `Connect()` を使う呼び出しの挙動を考慮し、通知中の解除や追加の扱いも定義します。 |
| 2 | シーンの環境設定と小さなUIヘルパー | OniTaiji の FieldScene と TestRPG の OutdoorScene に、時刻・BGM・ポストエフェクトの設定と、フォント取得から時刻表示を組み立てる処理があります。まず環境設定と、両方で使えるテキスト表示の生成を小さく共通化します。環境項目を省略した場合の引き継ぎも明示します。 |
| 3 | 静的配置データのJSON読み込み | `StaticObjectPlacement` と `MakeStaticObjects()` が配置の入口として揃っています。最初はこの配置データに絞って外部ファイルから読み込み、必須フィールドや不正行の報告方法を決めます。 |
| 実例が増えてから | Behavior と一時オブジェクトの共通化 | TestRPG の Stan はゲーム側に追従 Behavior を持ち、魔法と回復エフェクトはシーンがそれぞれ期限切れを回収します。同じ契約の利用箇所が増えた段階で、共通の追従 Behavior や寿命回収を検討します。 |

根拠となる実装とサンプルは [GameFlow.cpp](../../../ToyKit/src/KitCore/GameFlow.cpp)、[OniTaiji の終了処理](../../../Game/OniTaiji/src/GameApp.cpp)、TestRPG の終了処理（旧 `Game/TestRPG/TestRPG.cpp`）、[Signal.h](../../../ToyKit/include/KitSignal/Signal.h)、[FieldScene.cpp](../../../Game/OniTaiji/src/FieldScene.cpp)、OutdoorScene.cpp（旧 `Game/TestRPG/Scenes/OutdoorScene.cpp`）、Stan.cpp（旧 `Game/TestRPG/Actors/Stan.cpp`） を参照してください。

Lua やホットリロードは、設計方針にある長期候補です。着手する場合は、Prefab の生存を確認できるハンドル、購読解除、安定したデータ読み込みを先に試すと、公開する操作と寿命の境界を決めやすくなります。 [ToyKit 設計方針](../design/toykit.md)

GameFlow の終了・遷移の実装と確認項目は [GameFlow の見直し](../design/gameflow-review.md) を参照してください。
