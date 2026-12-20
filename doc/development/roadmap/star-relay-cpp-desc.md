# StarRelay を C++ の Desc と Lua で制作する

[StarRelay](../../../Game/StarRelay/README.md) を ToyKit 単体の制作例にする。ゲーム固有の実行データは Assets と Scripts に置き、最終的に Game/StarRelay/Studio を撤去する。ToyKit 標準素材は共用する。StarRelayRaw と OniTaiji の制作方法は維持する。

## 設計と移行の原則

- C++ は型付きの定義を直接渡す。JSON の生成、再パース、ファイルの自動生成を経由しない。JSON を使う作品も同じ検証・適用処理を通す。
- 入力元は定義ごとに明示する。ファイルの有無で C++ と JSON を切り替えない。移行した JSON と旧参照を同じ段階で撤去し、ビルド先に古いコピーがあっても使わない。
- 作品ごとに制作構成を固定する。C++ 定義を上書きできるように見せたり、実行時に無視される JSON を保存したりしない。ゲームの挙動と検証規則は Kit と作品が所有する。
- 各段階で既存 API を確認し、Kit に新たな入力 API が必要なら用途・寿命・既存経路への影響を提示して追加前に判断する。先回りして一括登録 API を作らない。

## 手順と完了条件

1. **Layout**　Run の地形、範囲、プレイヤー、師匠、星 8 個、トゲ 3 経路、画面効果を SceneLayoutDesc で定義する。地形への接地、診断、再開を共通処理で検証し、Run の Layout.json を撤去する。JSON 作品の新規作成と編集も回帰確認する。
2. **Environment と Audio**　環境と音声を型付き設定で初期化する。描画、BGM、音量、再開後の復元を確認する。
3. **HUD**　HudLayoutDesc で表示を定義する。スロットの検証、得点、残り時間、クリアと時間切れの表示を確認する。
4. **Character と StateGraph と Behavior**　Toby と Master の定義、状態遷移、行動と必要な Action をコードに移す。C++ と Lua の行動、入力、配達、異常な定義の検出を確認する。
5. **Lua の移動と Studio の撤去**　ゲーム固有の Lua は `Game/StarRelay/Scripts/Behaviors/`、監査・補完用の生成ファイルは `tools/Generated/StarRelay/` に置く。通常ビルドで Scripts をコピーし、起動・検査で Studio が再生成されないことを確認する。
6. **独立性と制作手順**　Kit 単体の検証と Designer 連携を分離する。実際の Application で Gear、Studio、ToyGen への不要な依存がないことを確認する。README とサンプルを C++ と Lua から始める手順に更新する。
7. **制作構成の固定と Studio 自動探索の撤去**　StarRelay は Kit 単体、OniTaiji は Gear を使用する。

各段階で該当する回帰テストと StarRelaySmoke の GL・Vulkan、クリア・時間切れ・リスタートを確認する。最後にランチャー、--game、StarRelay の Gear 非依存性、OniTaiji の JSON 編集も確認する。

## Phase 4 の分割

状態遷移、キャラクターの身体、行動の実装を別々に移す。各段階でゲームと Designer のテストを分け、移行前のファイルをゲームのテスト用に残さない。

| 段階 | 移行するもの | 完了の確認 |
|---|---|---|
| 4.1 | Toby の Courier を既存の StateMachinePreset と AssignTo で登録 | StateGraphs の Courier と Toby の割り当て欄を撤去。Field の C++ 入力と一時的な Lua 切替を確認 |
| 4.2 | Designer の編集・監査テストに必要な JSON をテスト側で構築 | ゲームの Receptionist を変更しなくても編集、差分、監査の回帰テストが成立 |
| 4.3 | Master の Receptionist と巡回例 ReceptionistPatrol を C++ で定義 | 距離による出迎えと離脱、巡回への切替、Lua と C++ の両方を確認。状態定義 JSON を撤去 |
| 4.4 | Toby の身体、モーション、入力の設定を C++ から生成 | プレイヤー生成、ジャンプ、磁石、衝突、再開が成立。Toby のキャラクター JSON を撤去 |
| 4.5 | Master の身体と NPC 登録を C++ に移行 | 接地、会話、配達、診断を確認。キャラクター JSON と自動探索への依存を撤去 |
| 4.6 | Courier・Welcome・Patrol の Lua ファイル、必要な Action、既定値の対応をコードに移行 | 行動の付随 JSON を撤去し、Lua の依存検査を維持。Scripts の配置変更は Phase 5 で実施 |

Designer の検査用に更新していた生成 API は Phase 5 でゲームフォルダから外した。実行時の定義は生成 API に依存しない。

## Phase 7 の分割

ランチャーと `--game` は作品選択に使う。Kit 作品への GearDebug・GearEditor の後付けはサポートしない。Gear 内部の Debug と Editor の分離、Kit の JSON 読み込み能力、C++ と Lua の共通登録方法は維持する。配布対応は対象外とする。

| 段階 | 作業と完了条件 |
|---|---|
| 7.1 | 起動ごとの Gear 選択、後付け専用の分岐・ビルド・テストを撤去する。StarRelay は直接起動・一覧・ツールからの遷移でも Gear を使わない。 |
| 7.2 | Assets・Scripts・Shaders の基点を KitGear マウントから独立させる。 |
| 7.3 | Studio 使用作品を明示し、Kit の既定の探索を撤去する。OniTaiji・CoolClock・Starter の既存データを確認する。Kit API の追加は事前に判断する。 |
| 7.4 | Character・Lua 宣言・BehaviorOverrides の暗黙の探索を整理し、古い Studio が StarRelay に影響しないことを検証する。 |
| 7.5 | ランチャーの作品別構成を登録情報に集約し、再マウントやツール連携を含めて起動経路を統一する。 |
| 7.6 | 旧仕様の参照・依存を再点検し、Kit 単体と Gear 作品の起動、編集、再開を回帰確認する。 |

### Phase 7.6 の確認項目

- StarRelay の単体テストでは起動から再開までを確認する。旧ビルドの Studio を一時的に再現し、キャラクター、Lua 宣言、行動の上書き、環境プリセットが混入しないことを検査する。
- シーンと環境プリセットの実行時パスはマウント設定に従う。Designer が作品パスを直接指定して一覧を取得する経路は維持する。
- 通常構成では Gear のデバッグ表示、編集と再開、Designer のプレビュー、OniTaiji のキャラクター編集を確認する。
