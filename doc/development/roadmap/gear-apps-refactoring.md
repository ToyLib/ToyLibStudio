# ToyKit Gear アプリのリファクタリング計画

対象は `ToyKitGear/Apps`。既存の [Asset Designer 統合計画](asset-designer-integration.md) と [Game Flow Designer 統合計画](game-flow-designer-integration.md) の操作方針を維持する。画面構成、ショートカット、保存形式、起動方法は変更しない。GearDebug、ゲーム内エディタ、ランチャーの再設計は対象外とする。

## 優先順位と判断根拠

AssetDesigner にはすでに文書識別と履歴のための Key、History、NeedsSave があり、Workspace と各 Editor が連携する。一方、CharacterDesigner.cpp（調査時 2,259 行）はファイル選択、モデル交換、当たり判定、アニメーション、試遊画面を扱う。BehaviorDesigner.cpp（1,821 行）もグラフ、パラメータ、Lua 編集を扱う。まず、これらを個別に変更・検証できるようにする。行数は調査の手掛かりとし、分割の単位は編集対象と状態の寿命で決める。

## 実装順と完了条件

各段階を独立して取り込める差分にする。現状と期待動作が違う場合は再現手順を残し、不具合修正を移動作業から分ける。

1. **編集状態の回帰テストを先に追加する。** 最初の PR は tests/Studio と tests/Smoke/AssetDesignerSmoke.cpp の既存ケースを照合し、不足分だけを追加する。下表のうち履歴と判定は StudioTests、画面をまたぐ操作は一時プロジェクトでのスモークテストに置く。自動化できない操作は手順と結果を記録する。製品コードを動かす前に基準結果を残す。
2. **Character の Inspector を切り出す。** まず EditParts、EditWindows、Colliders、Sensor を既存の AppearancePanel などと同じ粒度でまとめる。次に MotionTransitions と Animations を分離する。各パネルに必要な型付きデータと操作だけを渡し、履歴の確定は既存の呼び出し側に残す。操作ごとの Undo 回数、選択中のクリップ、ガイド表示を分割前と比較する。
3. **Character の文書操作と試遊を整理する。** Files、SwitchCharacter、ApplyModel の呼び出し経路を追い、文書移動は Workspace、モデル交換に伴う編集は Character 側に集める。Suspend、Resume、StopRuntime の順序を維持し、TestViewport と DrawGuides の表示処理を分離する。既存の RuntimePreview を再利用する。試遊中の別文書への移動、復帰、終了で再生や入力が二重にならないことを確認する。
4. **Behavior の編集機能を分割する。** Graph・Connect・Trigger、状態とパラメータの Inspector、Lua 作成・参照の順で分ける。選択状態とモード切替は BehaviorDesigner に残し、保存と復元は BehaviorProject を経由する。遷移先、Lua の参照、未保存状態をモード切替と保存後の再読込で確認する。
5. **他アプリは重複を確認してから着手する。** Object、Particle、Projectile、Terrain、Item で保存判定とプレビューの開始・停止を比較する。同じ挙動を複数箇所で確認できた処理だけを AssetDesigner 内に集約する。FlowDesigner は Document と Workspace の境界を維持し、Navigation と各 Editor の保存確認を点検する。AssetBrowser と GearConfig は探索・起動とプロジェクト設定に固有の処理を残す。共通化候補ごとに利用箇所とテストを示せなければ変更を見送る。

## 回帰確認

| 操作 | 期待結果 |
| --- | --- |
| 空の新規文書に入力し、保存をキャンセル | 入力済みの下書きが残り、空の文書と区別される |
| A を編集し B を開いて A に戻る | A の選択・履歴・編集値が復元され、B の履歴と混ざらない |
| 保存後に Undo、Redo、再び Undo して別の変更 | 保存時点と変更表示が一致し、分岐前の Redo が無効になる |
| 保存失敗、外部変更、再読込キャンセルを個別に試す | 下書きが無断で失われず、保存失敗時に移動しない |
| Projectile から Particle を編集・保存して戻る | 元の発射条件で更新した効果を確認できる |

## 依存関係と検証

- 読込・検証・保存・削除・外部変更検出・失敗時の復元には ToyKit の型付き API を使う。機能が不足する場合は ToyKit の API、テスト、文書を先行して更新する。Gear 側で JSON を扱わない。
- cmake/ProjectTargets.cmake では CharacterDesignerPanels のソースが明示列挙される。分割した実装は利用元に合わせて登録し、StudioTools との二重コンパイルや逆依存を避ける。
- 各 PR で Studio 構成の StudioTools と StudioTests をビルドし、関連テストを実行する。文書操作は AssetDesignerSmoke、試遊は DesignerPreviewSmoke、Lua は LuaActionScan も対象にする。対象ゲームの設定で生成されるターゲットを確認する。
- 最終確認ではランチャーと直接起動の両方を試す。共通ライブラリの依存を変更した場合は [Kit 単体と GearDebug 構成](toykit-gear.md) もビルドする。実行環境、通過したケース、未確認事項を PR に残す。
