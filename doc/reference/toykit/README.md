# ToyKit API リファレンス

[ToyKit でゲームを作る](../../toykit/README.md)

[ToyLib API リファレンス](../toylib/README.md)

ToyKit は ToyLib の Actor、Component、UI を組み合わせて、シーンとゲーム内のオブジェクトを組み立てるための C++ ツールキットです。通常は [`ToyKit.h`](../../../ToyKit/include/ToyKit.h) をインクルードします。名前空間は `toy::kit` です。

開発用 UI は `toy::kit::gear` にあります。使う機能のヘッダーを個別に読み込み、[対応するターゲット](../../development/architecture/toylib-toykit.md#cmake-のビルド単位)をリンクします。登録例は [ImGui の開発用パネル](../toylib/12-engine-developer.md#imgui-の開発用パネル) にあります。

地面の配置からキャラクターの操作、クリア・敗北時の遷移までの手順は [ToyKitでフィールドを作り、ステージを進める](../../toykit/field.md) を参照してください。

| 章 | 内容 |
|---|---|
| [1. KitCore・KitScene・KitUI](01-kit-core.md) | シーンの構築と遷移、ポーズメニュー、ステートマシン |
| [2. KitPrefab・KitCharacter・KitObject・KitProjectile](02-kit-prefab.md) | キャラクター、飛翔物、静的オブジェクトの構成・操作・配置 |
| [3. KitBehavior・KitSpawn・KitGameplay](03-kit-behavior.md) | Prefab と振る舞いの組み合わせ、追跡・逃走 |
| [4. KitSignal](04-kit-signal.md) | 衝突、接地、ロックオン状態の通知 |
| [5. KitCharacter](05-kit-character.md) | モデル定義、Character Designerとの連携、JSONからの敵・NPC生成 |
| [6. KitObject](06-kit-object.md) | Object Designer の定義、Actor への配置、エフェクトの追従 |
| [7. KitScenario](07-kit-scenario.md) | セリフ、ナレーション、選択肢、終了通知 |
| [8. KitUI/HUD](08-kit-hud.md) | HUD の表示枠、親子配置、アンカーと座標計算 |
| [9. KitScenario（会話演出）](09-kit-cutscene.md) | 二人の会話構図、振り向き、視点の復帰と中断 |
| [10. Desc と作品の既定値](10-kit-defaults.md) | ProjectDefaults、JSON テンプレート、個別設定の適用順 |

現行APIを使う上での課題と追加機能の優先順位は [機能候補](../../development/roadmap/toykit.md) にまとめています。設計方針や Actor の寿命管理については、[ToyKit 設計方針](../../development/design/toykit.md) と [Actor ライフサイクルのルール](../../toykit/actor-lifecycle.md) を参照してください。

## 制作中の逆引き

[宣言索引](headers.md) · [Prefab と Signal の役割](prefab-signal.md)

| 症状 | 確認する宣言 | 最初の確認 |
|---|---|---|
| 作品の開始時に失敗 | [GameApplication](../../../ToyKit/include/KitCore/GameApplication.h) | ConfigureGame が返す ID が登録済みか。初期シーンを作れない場合は例外 |
| 制限時間が減らない | [TimedRound](../../../ToyKit/include/KitGameplay/TimedRound.h) | Ready で Start し、Update に秒数を渡したか |
| 演出が見えない | [ParticleDefinition](../../../ToyKit/include/KitParticle/ParticleDefinition.h) | Attach の戻り値と配置先 Actor の寿命を確認 |
| 設定が別の場所に保存された | [StudioPaths](../../../ToyKit/include/KitStudio/StudioPaths.h) | プロジェクトと実行時の作業ディレクトリを確認 |

## 開発機能とランチャー

ランチャーは [Studio](../../../Studio/Launcher/Launcher.h) が管理し、GameApp に組み込みます。ToyKit のリンクだけでは利用できません。以下の開発機能は引き続き ToyKit から利用できます。名前空間は `toy` です。

| 宣言 | ヘッダー |
|---|---|
| `ImGuiSystem` | [GearUI/ImGuiSystem.h](../../../ToyKitGear/include/GearUI/ImGuiSystem.h) |
| `DebugMonitor` | [GearDebug/DebugMonitor.h](../../../ToyKitGear/include/GearDebug/DebugMonitor.h) |

[UI の有効化とパネルの登録例](../toylib/12-engine-developer.md#imgui-の開発用パネル) · [追加描画と移行手順](../../development/roadmap/toykit-imgui-overlay.md)

## ソースの配置

公開ヘッダーは `ToyKit/include/<モジュール>`、実装と非公開ヘッダーは `ToyKit/src/<モジュール>` に置きます。ゲーム共通の素材は `ToyKit/Assets`、新規ゲームのひな形は `ToyKit/Templates` にあります。

- アプリケーションとシーン遷移は KitCore、シーンの構築・配置・環境・診断は KitScene です。
- Studio のパスと設定は KitStudio、プレイ中の編集画面は GearEditor です。
- KitPrefab が本体の共通基盤です。具体的な本体は KitCharacter、KitObject、KitProjectile、演出用の粒子は KitParticle にあります。
- 行動制御は KitBehavior、キャラクター固有の操作と戦闘は KitCharacter の Control と Behavior にあります。
- 計時・リソース・インタラクションは KitGameplay、出現管理は KitSpawn、イベントは KitSignal にあります。
- メニューと HUD は KitUI、会話とカメラ演出は KitScenario にあります。
