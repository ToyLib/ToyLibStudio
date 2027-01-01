# ToyKit API リファレンス

[ToyKit でゲームを作る](../../toykit/README.md)

[ToyLib API リファレンス](../toylib/README.md)

ToyKit は ToyLib の Actor、Component、UI を組み合わせて、シーンとゲーム内のオブジェクトを組み立てるための C++ ツールキットです。通常は [`ToyKit.h`](../../../ToyKit/include/ToyKit.h) をインクルードします。名前空間は `toy::kit` です。

開発用 UI は `toy::kit::gear` にあります。使う機能のヘッダーを個別に読み込み、[対応するターゲット](../../development/architecture/toylib-toykit.md#cmake-のビルド単位)をリンクします。登録例は [ImGui の開発用パネル](../toylib/12-engine-developer.md#imgui-の開発用パネル) にあります。

地面の配置からキャラクターの操作、クリア・敗北時の遷移までの手順は [ToyKitでフィールドを作り、ステージを進める](../../toykit/field.md) を参照してください。

| 章 | 内容 |
|---|---|
| [1. KitCore・KitScene・KitUI](01-kit-core.md) | シーンの構築と遷移、ポーズメニュー、ステートマシン |
| [2. Prefab とゲームオブジェクト](02-kit-prefab.md) | キャラクター、飛翔物、静的オブジェクトの構成・操作・配置 |
| [3. Agent と出現管理](03-kit-behavior.md) | Prefab と振る舞いの組み合わせ、追跡・逃走 |
| [4. KitEvent](04-kit-event.md) | イベントの登録・検証、衝突・接地・ロックオン状態の通知 |
| [5. KitCharacter](05-kit-character.md) | モデル定義、Character Designerとの連携、JSONからの敵・NPC生成 |
| [6. KitWorld/Object](06-kit-object.md) | Object Designer の定義、Actor への配置、エフェクトの追従 |
| [7. KitScenario](07-kit-scenario.md) | セリフ、ナレーション、選択肢、終了通知 |
| [8. KitUI/HUD](08-kit-hud.md) | HUD の表示枠、親子配置、アンカーと座標計算 |
| [9. KitScenario（会話演出）](09-kit-cutscene.md) | 二人の会話構図、振り向き、視点の復帰と中断 |
| [10. Desc と作品の既定値](10-kit-defaults.md) | ProjectDefaults、JSON テンプレート、個別設定の適用順 |
| [11. KitGameplay/Party](11-kit-party.md) | 加入記録、途中参戦、戦闘不能からの復帰、対象選択 |
| [12. KitGameplay/Encounter](12-kit-encounter.md) | ボスの追跡、HP 下限、増援と全滅判定 |

実装済みの機能と今後の検討項目は [機能候補](../../development/roadmap/toykit.md) にまとめています。設計方針や Actor の寿命管理については、[ToyKit 設計方針](../../development/design/toykit.md) と [Actor ライフサイクルのルール](../../toykit/actor-lifecycle.md) を参照してください。

## 制作中の逆引き

[宣言索引](headers.md) · [Prefab と Signal の役割](prefab-signal.md)

| 症状 | 確認する宣言 | 最初の確認 |
|---|---|---|
| 作品の開始時に失敗 | [GameApplication](../../../ToyKit/include/KitCore/Application/GameApplication.h) | ConfigureGame が返す ID が登録済みか。初期シーンを作れない場合は例外 |
| 制限時間が減らない | [TimedRound](../../../ToyKit/include/KitGameplay/TimedRound.h) | Ready で Start し、Update に秒数を渡したか |
| 演出が見えない | [ParticleEffectDesc](../../../ToyKit/include/KitWorld/Particle/ParticleEffectDesc.h) | AttachParticle の戻り値と配置先 Actor の寿命を確認 |
| 設定が別の場所に保存された | [DefinitionPaths](../../../ToyKit/include/KitCore/Project/DefinitionPaths.h) | プロジェクトと実行時の作業ディレクトリを確認 |

## 開発機能とランチャー

ランチャーは [Studio](../../../Studio/Launcher/Launcher.h) が管理し、GameApp に組み込みます。ToyKit のリンクだけでは利用できません。以下の開発機能は引き続き ToyKit から利用できます。名前空間は `toy` です。

| 宣言 | ヘッダー |
|---|---|
| `ImGuiSystem` | [GearUI/ImGuiSystem.h](../../../ToyKitGear/include/GearUI/ImGuiSystem.h) |
| `DebugMonitor` | [GearDebug/DebugMonitor.h](../../../ToyKitGear/include/GearDebug/DebugMonitor.h) |

[UI の有効化とパネルの登録例](../toylib/12-engine-developer.md#imgui-の開発用パネル) · [追加描画と移行手順](../../development/roadmap/toykit-imgui-overlay.md)

## ソースの配置

[機能別ディレクトリ一覧](../../development/architecture/toylib-toykit.md#toykit-のファイル配置) · [ヘッダーと宣言の索引](headers.md)

公開ヘッダーは `ToyKit/include/<モジュール>`、実装と非公開ヘッダーは `ToyKit/src/<モジュール>` に置きます。ゲーム共通の素材は `ToyKit/Assets`、新規ゲームのひな形は `ToyKit/Templates` にあります。

- アプリケーションとシーン遷移は KitCore、シーンの構築・配置・環境・診断は KitScene です。
- プロジェクトのパス解決は `KitCore/Project`、素材管理とディレクトリ設定は `KitStudio`、プレイ中の編集画面は GearEditor です。
- KitWorld/Prefab が本体の共通基盤です。具体的な本体は KitCharacter、KitWorld/Object、KitGameplay/Projectile、演出用の粒子は KitWorld/Particle にあります。
- Prefab に行動を組み合わせる共通機能は `KitGameplay/Agent` にあります。キャラクターの行動定義と状態遷移は `KitCharacter/Behavior`、移動や攻撃の実装は `KitCharacter/Actions`、入力処理は `KitCharacter/Control` にあります。
- 計時・リソース・インタラクションは KitGameplay、出現管理は KitGameplay/Spawn、イベントは KitEvent にあります。
- メニューと HUD は KitUI、会話とカメラ演出は KitScenario にあります。

## 定義の編集と保存

[Desc・JSON・API の関係](../../development/architecture/desc-json-api.md) に、パスの決め方と Designer からの保存手順をまとめています。

読み込んだ定義を保存時の比較用に残し、そのコピーを編集します。値を元に戻すと未保存の表示も消えます。プレビューの視点や再生位置は比較に含めません。

```cpp
auto original = toy::kit::ReadObject(file);
auto draft = original;
draft.scale = 2.f;
toy::kit::ValidateReferences(paths, draft);
toy::kit::SaveObject(paths, file, draft, &original);
original = draft;
```

ここで `paths` は対象ゲームの `DefinitionPaths`、`file` はオブジェクト定義の実ファイルです。保存が失敗した場合は比較用の値を更新せず、ファイルを再読み込みして差分を確認します。

| API | 新規作成 | 更新 |
|---|---|---|
| `SaveProjectile(paths, file, desc, original)` | 第 4 引数を省略 | 読み込み時の定義へのポインター |
| `SaveObject`、`SaveParticle`、`SaveCapture` | 第 3 引数を省略 | 読み込み時の定義へのポインター |
| `character::SaveCharacter`、`runtime::WriteDefinition` | 第 3 引数を省略 | 読み込み時の定義へのポインター。第 1 引数は保存先ディレクトリ |
| `SaveFlow` | 第 3 引数に `nullptr` | 読み込み時の `FlowDocument` へのポインター |

新規作成は既存ファイルを上書きしません。更新では保存済みの定義とディスク上の内容を照合し、変更を書き込む前に元ファイルを `.bak01` などに退避します。フェーズと会話の編集では [SaveJsonDocument](../../../ToyKit/src/KitStudio/Document/JsonDocument.h) が読み込み時の原文を保持する変数を更新します。HUD と地形は空白や改行も含めて原文を照合します。地形を復元するときは同じ番号の定義と高さデータを組み合わせます。

[DefinitionFiles](../../../ToyKit/include/KitStudio/Asset/AssetReferences.h) はサブフォルダーも含めて ID を照合します。Object と Particle は同じ種類の定義に同名のファイルが複数あると解決できません。フェーズの配置 ID と会話 ID の確認方法は [KitScenario/Phase](../../toykit/phases.md) を参照してください。

[KitGameplay/Progress と KitCore/Save](13-kit-save.md) では進行と所持品を保存します。

[ActionRPG テンプレート](14-action-rpg.md) から新しい戦闘シーンを作成できます。

[演出・戦闘エディタ](15-direction.md) でカメラの時系列とボスの形態変更を調整します。
