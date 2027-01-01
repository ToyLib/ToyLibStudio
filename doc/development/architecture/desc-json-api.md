# Desc・JSON・API の関係

[全体構成](toylib-toykit.md) · [ToyKit の定義と保存](../../reference/toykit/README.md#定義の編集と保存)

ゲームと Designer は ToyKit の型と API を共有する。Designer で項目を変更すると、メモリ上の編集値が変わる。保存時に ToyKit が値を検証し、ファイルへ反映する。

```mermaid
flowchart LR
    D["ToyKitGear<br/>入力・プレビュー・保存操作"] -->|"編集した値"| A["ToyKit API<br/>検証・変換・競合検出"]
    A -->|"Desc・Asset"| D
    A <-->|"読み書き"| J["JSON・関連する Lua"]
    G["ゲーム"] -->|"ID・パス"| A
    A -->|"読み込んだ定義"| G
```

## どこに何を持たせるか

| 対象 | 責務 | 例 |
|---|---|---|
| Desc | ゲームと編集画面が使う型付きの定義、既定値 | `ProjectileDesc`、`HudLayoutDesc` |
| Asset | 定義と、解決した外部データ | `ProjectileAsset` は定義と個別・グループ用 Lua のソースを持つ |
| JSON | ディスク上の保存形式。キー、バージョン、値の省略規則は ToyKit が管理する | 飛翔体の JSON は Lua のファイル名を記録する |
| Document / Project | 保存先、読み込み時の状態、競合検出、複数ファイルの保存・復元 | `ProjectileDocument`、`HudDocument`、`BehaviorProject` |
| Designer | 編集値と閲覧状態、入力、プレビュー、タブ間の通知、エラーの表示 | カメラ位置や選択中のスロットは保存対象外 |

共通素材の物理配置は `ProjectPaths::StandardRoot` で決める。作品のマウントがないツールはランチャーが共通素材を登録する。ToyLib の `Application::Initialize` は呼び出し側が登録したマウントを維持する。

定義の読み込みでは `DefinitionPaths::Source`、`JsonSource`、`SourceDirectory` を使う。マウント内での相対位置とシンボリックリンクを検査し、未配置ファイルの扱いは各 JSON API が決める。Character は `Definitions/Characters/` 以下、Terrain は `Definitions/Terrain/<ID>.terrain.json` と同じ場所にある高さデータを対象とする。一般の素材を解決する `Resolve` だけでは定義の種別を検査できない。

保存 API には作品の `DefinitionPaths` を渡す。GameFlow、Events、Difficulty、StateGraph は論理パスから保存先を確定する。Character、Object、Particle は割り当て先のサブフォルダーを許可し、ファイル名と ID の一致を確認する。Scenario はファイル名と eventID を独立して扱う。Capture と Projectile は割り当て先の直下に保存する。Terrain は JSON と高さデータの両方を保存前に検証する。

既定配置とカスタム配置の両方で、定義ルートから保存先までのシンボリックリンクや親ディレクトリ参照を拒否する。マウント後にフォルダーが差し替わる場合に備え、書き込み時にも検証する。ビルド用の API 一覧は生成用マウントの出力先を基準に検証する。

作品の配置規約は `Game/ProjectData.h` が管理する。ゲーム起動、標準素材の配置、API 生成は `ProjectConfig` で同じ設定を解決する。設定ファイルが存在しない場合だけ標準配置を使う。設定が読めない場合や保存先が不正な場合はマウント前に失敗し、既存のマウントを維持する。ゲーム起動時は `Mounts` 工程の `StartupError` となり、`main` がログとエラーダイアログに表示して終了する。Designer は該当作品を一覧から除外し、GearConfig では修正用に表示する。生成ツールは作品ディレクトリを入力にして、ビルド時は生成先だけを切り替える。監査ツールも `CharacterAPI Game/OniTaiji --paths` の結果を使う。

Scene Editor と HUD は実行時のマウントを共有する。Layout、Audio、Environment、Phases、HUD 割り当ての保存では `DefinitionPaths::SceneDestination` でファイル種別、シーン ID、プリセット ID を検証する。既存の物理パスも `IsSceneDestination` で同じ規則と照合する。HUD 本体は `HudDestination` で ID から決定する。いずれも保存のたびに定義ルートからファイルまでのシンボリックリンクを拒否する。

## シーン定義と実行状態

各 JSON API がファイルの有無を確認し、原文の取得と解析を行う。`LoadFlow` と `LoadPhases` は未配置時に `nullopt` を返し、既存ファイルの解析エラーは呼び出し側に伝える。`OpenSceneLayout` は未配置時に新規文書を返す。編集用の `ReadScenarioDocument` と `LoadPhases` は解析に使用した原文を返し、保存時の競合検出に利用する。Resolver は C++ 定義の優先順位、参照解決、登録、診断を担当する。

[SceneDefinitionResolver](../../../ToyKit/include/KitScene/SceneDefinitionResolver.h) は `IScene::Init` で `DefinitionPaths` とシーン ID を受け取り、構築フックの順に定義を解決する。`IScene` はこの Resolver を `Unload` まで保持し、`ReloadDefinitions`、地形の下書き解決にも再利用する。[SceneDefinitions](../../../ToyKit/include/KitScene/SceneDefinitions.h) は台本、実行用の配置、読み込みエラー、選択済みの難易度を保持する。編集原本は [SceneEditingSession](../../../ToyKit/include/KitScene/SceneEditingSession.h) がシーン終了まで保持する。

1. 粒子を準備して `DefineEnvironment()` を呼ぶ。C++ で指定されなかった環境、プリセット、音声を解決する。
2. 台本を準備して `DefineWorld()` を呼ぶ。配置と難易度を確定し、キャプチャ、地形、配置物の定義を解決する。C++ の配置が不正なときはエラーを保持し、ファイルへ切り替えない。
3. `IScene` が配置を適用し、キャラクター定義を更新して検査する。`OnLayoutLoaded()` 後にフェーズと依存先を検証し、開始後にキャラクターを生成する。
4. `DefineUI()` と会話登録の後に HUD を解決し、バインドを検査して表示する。Designer の再読込も同じ解決処理を使う。

ゲームは C++ で組み立てた Desc と、JSON API から取得した Desc を同じ実行処理に渡せる。実行側は保存先や JSON のキーを扱わない。

| 対象 | 定義 | 読み書き・編集 | 実行 |
|---|---|---|---|
| HUD | `HudLayoutDesc` | `HudJson.h`、`HudDocument` | `HudBindings::SetLayout` |
| 音声 | `SceneAudioDesc` | `SceneAudioDocument` | `SceneAudio::Apply` |
| 環境 | `EnvironmentDesc` | `EnvironmentDocument` | `EnvironmentPresetCache` → `EnvironmentAsset` → `EnvironmentRuntime::SetSettings` |
| 地形 | `TerrainDesc` | `ReadTerrain`、`SaveTerrain`、`TerrainDocument` | `TerrainGeometry`、`TerrainSurface`、`SceneStage` |
| フェーズ | `PhaseDesc` | `ReadPhases`、`ParsePhases`、`PhasesJson` | `PhaseController::Start` |
| 敵の難易度 | `SpawnDifficultyDesc` | `LoadSpawnDifficulty`、`SaveSpawnDifficulty` | `SceneCharacters::PlaceLayout` |
| シナリオ | `ScenarioDesc` | `LoadScenario`、`ParseScenarioDocument`、`ScenarioJson` | `ScenarioPlayer::Play` |

Gear は `IScene::Editing()` から Layout、Audio、Environment の編集 API を利用する。Document は読み込み・保存に成功した時点の設定と競合検出用の原本を保持する。再読み込みが失敗した場合は実行中の設定を維持する。環境の保存先は `Document().Path()`、プレビュー中の設定は `Runtime().Settings()` で参照する。

フェーズの実行状態は `PhaseController::Current()`、定義は `Desc()` で参照する。シナリオの編集座標は `ScenarioDocument` に保持し、`Build()` で再生用の定義を作る。

## 定義と JSON API のヘッダー

定義を受け取るコードは定義ヘッダーを使う。ファイルの読み書きや JSON 文字列の変換を行う箇所で JSON API をインクルードする。

| 対象 | 定義 | JSON API | 実行時の利用 |
|---|---|---|---|
| 作品の既定値 | `KitCore/Project/ProjectDefaults.h` | `KitCore/Project/ProjectDefaultsJson.h` | `GameFlow` が確定した値を保持する |
| シーン遷移 | `KitCore/Flow/FlowDefinition.h` | `KitCore/Flow/FlowJson.h` | `StartFlow` が遷移図を受け取る。編集座標は `FlowDocument.h` に閉じる |
| キャラクターの状態遷移 | `KitCharacter/Behavior/StateGraph.h` | `KitCharacter/Behavior/StateGraphJson.h` | `ValidateStructure` はメモリ上のグラフを検証する。差分の読み書きは JSON API が担う |
| 出現難易度 | `KitGameplay/Spawn/SpawnDifficultyDesc.h` | `KitGameplay/Spawn/SpawnDifficultyJson.h` | 選択済みの `SpawnDifficultyDesc` をスポーナー設定に適用する |

## 作品の既定値

`GameApplication` はマウント後に `LoadProjectDefaults(paths)` で定義ルート直下の `Defaults.json` を読み、`ConfigureDefaults` を呼ぶ。`GameFlow` は確定した [ProjectDefaults](../../reference/toykit/10-kit-defaults.md) を保持し、`ConfigureGame` と各シーンに同じ値を公開する。シーンごとに必要な Desc をコピーして個別設定を上書きする。既存の個別 JSON には暗黙にマージしない。

## 作品が渡す保存先

[Game/ProjectData.h](../../../Game/ProjectData.h) はこのリポジトリのゲームと Designer が共有する配置規約を定める。作品の `Entry.h` が `game_entry::ProjectData::Mount` を選び、起動時に `KitGear/Settings.json` を ToyKit の `LoadDirectorySettings` で読む。`DirectorySettings` は割り当てを保持し、指定されたルートに対して検証する。GearConfig は `DirectorySettingsDocument` で編集し、未知の項目の保持と保存時の競合検出は ToyKit の JSON 実装が行う。設定がなければ標準のフォルダー名を使う。Designer は作品ごとに同じ配置設定を編集用 API とプレビューに渡す。

Gear の Asset Designer、Asset Browser、Flow Designer は、それぞれのワークスペースに [studio::Projects](../../../ToyKitGear/Apps/Common/Project.h) を持つ。作品の絶対パスをキーに、一覧取得または直接指定で初めて開いたときに `ProjectData` を読み込む。`Project` のコピーも同じ `DefinitionPaths` とイベントカタログを共有する。タブの切り替えや一覧更新では配置設定を読み直さない。設定変更はツールの再起動時に反映する。読み込みに失敗した作品は保持せず、設定修正後に再検索できる。

GearConfig の標準素材コピーには、開いている `DirectorySettingsDocument` の保存済み設定を使う。作品の切り替えと設定の保存時にコピー先のキャッシュを破棄する。

[ToyKit の DefinitionPaths](../../../ToyKit/include/KitCore/Project/DefinitionPaths.h) は作品ルートと、定義ルートおよび論理フォルダー名からの割り当てを受け取る。実行中の `DefinitionPaths(assets)` は `AssetManager` のマウント表を作成時点でコピーし、同じ `AssetMountTable` の処理で論理パスを解決する。`DefinitionPaths` のコピーは読み取り専用の設定を共有する。シーン内では `IScene::Paths()` を使い、診断、編集用 Document、Gear の素材候補と保存先も同じ設定を参照する。`AssetManager::PinMounts()` でゲームの初期化開始から終了まで、単独シーンでは初期化開始からアンロードまでマウントを固定する。利用中に異なる設定を指定すると、マウント表とキャッシュを変更する前に `std::logic_error` を送出する。終了後に再マウントすると次の初期化で反映される。初回シーン生成前の編集可否はアプリのマウントで判定する。未登録の `Definitions/` と `ToyKit/` は空のパスになり、Assets 内の同名フォルダーを探索しない。作品ごとに異なる保存先を指定でき、設定ファイルも必須ではない。

```cpp
using toy::kit::DefinitionPaths;
DefinitionPaths paths(game, {game / "Content", {
    {"Characters", "Actors"}, {"Models", "Art/Models"}, {"HUDs", "UI"}
}});
paths.Mount(assets);
auto catalog = toy::kit::character::ScanCharacters(DefinitionPaths(assets));
```

この例では `Content/Actors` を走査する。JSON 内の `Definitions/Models/...` は論理パスで、物理的には `Content/Art/Models/...` を参照する。論理マウント名は ToyLib の `Mount::Definitions` に集約している。`paths.Mount(assets)` が物理ルートとフォルダー設定を `AssetManager` に登録する。ゲームと Designer は同じ論理パスを使う。

このリポジトリでは `game_entry::DefinitionRoot(game)` が既定の物理ルート `game/KitGear` を返す。外部プロジェクトを移行するときは JSON やコード内の論理参照を `Definitions/...` に変更する。実フォルダー名、設定ファイルの場所、物理ファイルを指定するビルド手順は変えない。旧論理名の別名登録は行わない。

実ファイルから論理パスへの変換には `paths.Logical(file)` を使う。設定した保存先に戻せないファイルは空のパスを返す。モデル選択時は `paths.LogicalModel(file)` がリンク解決後の配置先を検査する。

定義の保存先は `paths.Directory(folder)`、ファイルは `paths.Resolve(logical)` で取得する。定義ルートが設定済みなら、ディレクトリが作成される前も同じ保存先になる。`Enabled()` はそのルートが実在するかを示す。定義ルート未設定時は定義パスが空になり、シーン定義を自動で読み込まない。素材の `Assets/Hero.gltf` と `Hero.gltf` は同じ作品の Assets マウントを参照する。

通常のキャラクターと会話演出の演者は、どちらも `ScanCharacters` が返す `CharacterEntry::path` を使う。演者には Player も指定できる。配置時に ID からファイル名を組み立て直さない。

スキルの発動音・命中音と飛翔体の命中音は `DefinitionPaths::ValidSEPath` で検証する。`Definitions/SE/`、`ToyKit/SE/`、`Assets/SE/` 以下のファイルを指定し、空の区切りや `.`、`..` を含む経路は使わない。

## パスと API の対応

- シーン ID と `DefinitionPaths::SceneFile` から `ScenePath(id, kind)` で論理パスを作り、`paths.Resolve(...)` でマウント先を取得する。列挙済みのシーンディレクトリには `SceneFileIn(directory, kind)` を使う。無効なシーン ID の場合は空のパスを返す。
- `EnvironmentPreset(scene, id)` は Default をシーン直下の環境ファイル、名前付きプリセットを Environments 配下に割り当てる。保存後の ID は `EnvironmentPresetId` で判定する。
- `TerrainId` で地形のファイル名を検証し、`TerrainHeight` で同じディレクトリの高さデータを取得する。読み込み、保存、一覧、編集で同じ規則を使う。
- `paths.BehaviorScript(name)` と `paths.ProjectileScript(name)` は Lua のファイル名を検査し、フォルダー割り当てと経路上のリンクを確認した物理パスを返す。

各定義の論理パスと標準フォルダー名は `DefinitionPaths` に集約する。ゲーム、Designer ともに同じ割り当てで JSON と Lua を個別に解決する。Gear Config で変更できる項目の例を示す。

| 論理名 | Settings.json の directories キー | 定義ルートからの標準位置 |
|---|---|---|
| StateGraphs | stategraphs | StateGraphs |
| BehaviorOverrides | behavioroverrides | BehaviorOverrides |
| BehaviorScripts | behaviorscripts | Scripts/Behaviors |
| GameBehaviorScripts | gamebehaviorscripts | Scripts/GameBehaviors |
| Projectiles | projectiles | Projectiles |
| ProjectileScripts | projectilescripts | Scripts/Projectiles |

例えば `projectiles` を `Magic/Spells`、`projectilescripts` を `Code/Flight` に割り当てると、`Magic/Spells/Ice.json` が参照する `Ice.lua` は `Code/Flight/Ice.lua` から読む。変更時は既存ファイルも移動してから再起動する。旧配置の探索は行わない。

C++ で登録する Lua は `GameBehaviorScripts/Guard.lua` と指定し、Designer で宣言する Lua は `Guard.lua` と指定する。同名でも別のフォルダーに解決される。移行時は作品直下の `Scripts/Behaviors` から登録用ファイルを定義ルートの `Scripts/GameBehaviors` に移し、登録名を変更して Character API を再生成する。

[BehaviorJson](../../../ToyKit/include/KitCharacter/Behavior/BehaviorJson.h) が宣言の解析・保存用文字列の作成・アクション更新・API 一覧と Lua 補完の生成を担当する。Registry は読み込まれた宣言と登録済みの実装を結び付ける。

以下は作品ルートからの標準パス。

| データ | 標準の物理パス | API |
|---|---|---|
| 撮影カメラ | `KitGear/Captures/<ID>.json` | [SceneCaptureJson](../../../ToyKit/include/KitWorld/Capture/SceneCaptureJson.h) の `LoadCapture`、`ReadCapture`、`SaveCapture` |
| キャラクター | `KitGear/Characters/<ID>.json` | [ReadCharacter / SaveCharacter](../../../ToyKit/include/KitCharacter/Definition/CharacterFile.h) |
| 行動定義 | `KitGear/StateGraphs/<ID>.json`、`KitGear/BehaviorOverrides/<キャラクターID>.json` | [BehaviorProject](../../../ToyKit/include/KitCharacter/Behavior/BehaviorProject.h) |
| 飛翔体 | `KitGear/Projectiles/<ID>.json` | [ProjectileDocument](../../../ToyKit/include/KitGameplay/Projectile/ProjectileDocument.h) の `Destination`、`Open`、`Save` |
| 飛翔体の Lua | `KitGear/Scripts/Projectiles/<名前>.lua` | `ProjectileDocument::SelectScript`、[DefinitionPaths::ProjectileScript](../../../ToyKit/include/KitCore/Project/DefinitionPaths.h) |
| HUD の割り当て | `KitGear/Scenes/<シーンID>/HUD.json` | [HudDocument](../../../ToyKit/include/KitUI/HUD/HudDocument.h) の `Assign`、`Reload` |
| アイテム | `KitGear/Items/<ID>.json` | `ItemDesc`、`ReadItem`、`LoadItemCatalog`、`ItemDocument::Open`、`Save`、`ChangedOnDisk`、`References`、`Delete` |
| メニュー | `KitGear/Menus/<ID>.json` | `MenuDocument::Open`、`Create`、`Preview`、`Save`、`Delete` |
| HUD の配置 | `KitGear/HUDs/<HUD ID>.json` | `HudDocument::Reload`、`Baseline`、`Save` |

## 編集から保存まで

### 飛翔体

1. `Open` が JSON と参照先の Lua を読み、編集用の `ProjectileAsset` を返す。Document は比較用の状態を保持する。
2. Designer が編集値を変更し、`ResolvePreview` でパーティクルや効果音の参照を確認する。別タブで保存先を開いていないかは Designer が確認する。
3. `Save` が Lua を検証し、変更分を先に書き、最後に `SaveProjectile` で JSON を保存する。別名保存時は既存 Lua を複製する。共有を選ぶと同じ Lua を参照する。
4. 保存に失敗すると、先に書いたファイルを逆順に復元する。書き込み後に外部で変更されたファイルは残し、復元できなかったパスを報告する。成功時は変更した Lua の一覧を返し、Designer が他のタブに通知する。

### HUD

シーンと Designer は [HudJson](../../../ToyKit/include/KitUI/HUD/HudJson.h) の `LoadHudAssignment` と `ReadAssignedHud` を共有する。シーンの診断は型付きの配置とゲーム内の参照先を照合する。表示中のウィジェットは [HudBindings](../../../ToyKit/include/KitUI/HUD/HudBindings.h) が管理する。

1. `Reload` がシーンの割り当てと配置を読み込む。割り当てがなければシーンと同じ ID を使う。既定の配置がなければ新規作成できる。指定された共有 HUD が見つからない場合はエラーを返す。
2. Designer は `Baseline()` のコピーを編集する。取り消し時は保存済みの値に戻す。
3. `Save` は割り当て、解決先、レイアウト原文を照合する。外部変更があれば上書きしない。共有 HUD の保存結果は同じ HUD を使う全シーンに反映される。
4. 割り当てを変更する場合は `Assign` の後に `Reload` する。再読込が失敗しても、直前に読み込めた配置と編集中の値を保持する。

## シーン診断

- 地形、キャラクター、配置物、粒子の解決時に、定義の出所、素材パス、失敗理由を `SceneLayoutReferences` に記録する。`SceneDiagnostics::CheckLayout` は配置から参照された項目の記録を使い、素材の存在を検査する。診断時には JSON の再読込や Behavior の再登録を行わない。
- Designer は下書きに追加した地形を `PrepareDraftTerrains` で事前解決する。HUD は下書きがあればそれを検査し、なければ最後の読み込み結果を使う。
- 配置候補の変更は `IScene::ReloadDefinitions(SceneReloadScope::SpawnAssets)` で一括反映する。粒子カタログを一度構築し、Object と Character の参照を解決してから登録を更新する。環境は保存済みの全プリセットと編集中の設定で粒子参照だけを更新し、編集原本と配置済みの個体を維持する。HUD は `ReloadDefinitions(SceneReloadScope::Hud)` で再読み込みする。配置済み地形はシーンを再初期化して更新する。

## 設定項目を追加するとき

1. ToyKit の定義型にフィールド、既定値、検証規則を追加する。
2. ToyKit の読み書き処理と、実行時データへの変換を更新する。形式を変更する場合は既存データも移行する。
3. Designer は型付きフィールドを編集し、対象の API を呼ぶ。API が足りない場合は ToyKit に追加する。
4. 保存・再読込の一致、入力不正、外部変更、関連ファイルの復元、ゲームとプレビューへの反映を確認する。

## 飛翔体と粒子

- `ProjectileDesc::Validate()` と `ParticleEffectDesc::Validate()` は定義の値を検証する。ファイルや Actor は不要。粒子の挙動は ToyLib の `ParticleDesc`、ID・テクスチャ・ライトを含む定義は ToyKit の `ParticleEffectDesc` が持つ。
- `ProjectileJson.h` と `ParticleJson.h` が JSON の変換と保存を担当する。`runtime::ResolveProjectile` は Lua を解決し、同じパスの読み込み結果と失敗を Behavior と共通のキャッシュに保持する。`Clear()` で破棄する。Designer は開くたびに新しいキャッシュを使い、保存前の外部変更検出は直接ファイルを読み直す。`SaveProjectile` は JSON のみを扱う。`ResolveProjectileParticles` は飛行用と任意の命中用の粒子を読み込み済みの `ParticleCatalog` から解決する。
- ゲームの自動配置ではシーンの定義更新時、Designer はプレビュー開始時に参照を解決する。`MakeProjectileCreateInfo` と `PlayProjectileImpact` は解決済みの粒子を受け取り、`AttachParticle` が配置ごとの倍率やオフセットを適用して Actor に取り付ける。

- `SceneDefinitionResolver::Characters` が作る `CharacterDefinitions` は解決済みの飛翔体と失敗結果をキャラクター間で共有する。キャッシュのキーは飛翔体ファイル、粒子と Lua のディレクトリ。更新時は新しいキャッシュを作り、生成済みの個体は保持している定義を使い続ける。
- ProjectileDesigner は `ProjectileDocument::ResolvePreview` で編集値が参照する粒子を ID ごとに一度だけ読み、素材を検証した結果をプレビューに使う。

## 配置物と局所照明

- `ObjectDesc::Validate()` は表示元の排他条件、判定箱、影、粒子参照、ライトを検証する。シーン登録時に `ResolveObject` が読み込み済みの粒子カタログから参照を解決し、配置時は `PlaceObject` がその結果を再利用する。
- `LocalLightDesc` は環境、キャラクター、配置物、粒子で共有する。各 JSON API は ToyKit 内部の共通変換処理を使う。ライトの生成と更新は `LocalLightRuntime` が担当する。
- `EffectActorDesc` は粒子本体と上書き用ライト、倍率を持つ。直接指定と JSON 文字列からの復元に対応し、`EffectActor` と飛翔体は `AttachEffect` で共通の生成処理を使う。

## 実行前の参照解決

- `EnvironmentDocument` がファイルの読み書きと保存競合の検出を担当する。`EnvironmentDocuments` はプリセット ID ごとの保存先と原本を保持し、`EnvironmentPresetCache` は解決済みの設定と粒子を保持する。環境ファイルがない場合も初期設定を Default として保持する。
- `SceneEnvironment::SwitchPreset` はキャッシュだけを参照し、未登録の ID では現在の環境を維持する。Designer の `OpenPresetForEditing` はファイルから開く。保存・作成・再読込の成功時だけ該当するキャッシュを更新する。別シーンへのコピーは編集元を変更しない。
- `EnvironmentAsset.h` の参照解決 API はシーンの `ParticleCatalog` を使う。`SceneEnvironment` が確定した `EnvironmentAsset` を Runtime に渡す。粒子の更新時には保存済みの各プリセットと編集中の設定を分けて再解決する。
- `ResolveCharacterTemplate` はキャラクター ID ごとに StateGraph と各状態の Lua ソースを解決する。プレイヤースキルが有効な場合は、弾と飛翔時・着弾時の粒子もここで解決する。ファイルの参照には `CharacterResolver` が保持する `DefinitionPaths` を使う。
- `CharacterResolver::ResolveScript` は解決済みの絶対パスをキーに、Lua Behavior の本文と読み込み失敗を `CharacterDefinitions` に保存する。複数のキャラクターや状態が同じファイルを参照しても、同じキャッシュでは一度だけ読み込む。未保存の `draftSource` は空文字列でも優先し、キャッシュには書き込まない。
- `CharacterDefinitions::Modules` は Behavior と標準 Utilities のディレクトリの組ごとに `LuaModules` を作る。動的なモジュール名にも対応するため、各ディレクトリ直下の有効な名前の Lua ファイルを事前取得する。ソースは Behavior 本体と同じ絶対パスのキャッシュで共有する。個体生成時と実行中の `require` はメモリ上のソースだけを参照し、実際に要求されたモジュールだけを VM 内でコンパイルして実行する。
- `CharacterTemplate` と各 Behavior は読み取り専用の本文を共有し、Lua VM とモジュールの状態は個別に持つ。シーンの `ReloadDefinitions(SceneReloadScope::SpawnAssets)` は新しいキャッシュで解決し直す。Designer ではグラフを開き直すときとプレビューの明示的な再読み込み時に各キャッシュをクリアする。保存時の外部変更検出はディスク上の最新の原文を使う。
- `CharacterRegistry` は登録と検索を担当する。`CharacterResolver` が Lua 宣言の読み込み、制作時の API 照合、`CharacterDefinitions` のキャッシュ利用を担当し、グラフと登録内容の整合性は `ValidateCharacterGraph` で検証する。`CharacterTemplate` と個体にはキャッシュを引き継がない。
- `CharacterRuntime` は準備済みの `CharacterAsset` を受け取る。状態への進入やスキル発動時に定義ファイルを読み直す必要はない。

### 台本と難易度の事前解決

- [ScenarioJson](../../../ToyKit/include/KitScenario/ScenarioJson.h) の `ReadScenarios` が台本の走査、解析、重複 ID の除外を担当する。Gear は走査結果のファイル情報とエラーを利用する。シーン初期化時は `SceneDefinitionResolver::Scenarios` が有効な定義だけを `ScenarioCatalog` に登録し、ファイル情報は保持しない。`IScene::GetScenario` はコードで登録した台本を優先し、フェーズの依存検証と `DialogueController` の再生可否判定が同じ定義を参照する。シーン終了時に登録と読込結果を破棄する。
- 配置が確定した時点で、スポーナーがあり `SetSpawnDifficulty` が未指定のときだけプロジェクトの難易度を読む。`SceneCharacters` には選択済みの `SpawnDifficultyDesc` を渡す。補正対象は配置のコピーで、編集用の原本は保持する。

### シーンのキャッシュと再生成

- シーン初期化時に `ReadParticleCatalog` で粒子定義を読み込む。配置、`PlayParticle`、環境とプリセット、プレイヤーの飛翔体が同じカタログを参照する。未登録の ID は `nullptr` を返す。編集後は `ReloadDefinitions(SceneReloadScope::SpawnAssets)` で更新する。
- `ReloadDefinitions(SceneReloadScope::SpawnAssets)` はキャラクター JSON の走査結果を保持し、自動登録する型ごとに `CharacterTemplate` を準備する。演出専用の配置には身体の定義だけを使う。ゲームが手動登録した生成関数は自動登録より優先する。
- 敵、NPC、仲間は `MakeEnemyFactory`、`MakeNPCFactory`、`MakeCompanionFactory` に解決済みの `CharacterTemplate` を渡して登録する。初回生成と再出現では同じ生成関数を使い、キャラクターやグラフの定義ファイルを読み直さない。
- `CharacterTemplate::Instantiate` は生成のたびに新しい Behavior と Lua VM を持つ `CharacterAsset` を作る。メッシュとモーションは生成時に確認する。更新済みの定義は次の配置・再出現から有効で、既存個体の状態は変えない。シーンを終了するとキャッシュを破棄する。

### 地形の定義と配置

[TerrainDesc](../../../ToyKit/include/KitWorld/Terrain/TerrainDesc.h) は高さグリッドと材質を保持する。コードから直接組み立てる場合も、読み込んだ場合も、同じ `Validate()` で寸法、高さの個数、色、UV の繰り返し、光沢を検証する。

[TerrainJson](../../../ToyKit/include/KitWorld/Terrain/TerrainJson.h) は `.terrain.json` と同名の `.height` を一組で扱う。新規保存先は `paths.Resolve(DefinitionPaths::TerrainFile(id))` で取得する。Terrain Designer と Layout の簡易編集では [TerrainDocument](../../../ToyKit/include/KitWorld/Terrain/TerrainDocument.h) の `desc` を編集する。`SaveAs` は新規作成、`Save` は読込時または前回保存時から両方のファイルが変わっていない場合の更新に使う。更新中に JSON の保存が失敗した場合は高さを元に戻す。

`SceneDefinitionResolver::LayoutAssets` が配置前に `capturePresets` と地形を解決する。カメラは登録済みの C++ 定義を優先し、配置と HUD は登録済みの定義だけを使う。地形は論理パスごとに一度解決し、`SceneTerrains` を `SceneStage` に渡す。[TerrainRuntime](../../../ToyKit/include/KitWorld/Terrain/TerrainRuntime.h) が定義から頂点と材質を生成し、描画と衝突判定に同じ形状を使う。テクスチャを読み込めない場合も地形の色と衝突面を維持する。

## 起動とセッションの境界

1. ToyLib は `ReadStartupSettings` で Launcher と Gear に描画設定、言語、テーマを渡す。アプリ本体も同じデコードを使用する。読み取り専用の参照ではユーザー設定を作らない。
2. ToyKit はマウントを固定し、`ProjectDefinitionResolver` から既定値とイベントを取得する。作品の `ConfigureGame` 後にフローを検証し、自動登録と開始シーンの決定を行う。`StartupError` は失敗した工程またはファイルと原因を保持する。
3. 作品が選択したカタログは不変の定義として共有する。所持数、選択中の対象などの状態は作品側で保持する。鬼退治ではシーン構築時に所持品を接続し、`DefineUI` で供給元を登録してから `RequireMenu` を呼ぶ。タイトルの Ready で所持数をリセットする。

### 検証と編集

- `ItemDesc::Validate` と `MenuDesc::Validate` は定義自体を検査する。アイコンの論理パスは `ValidateIcon`、ファイルの存在は `RequireIcon` で確認する。アイコンを修復できるよう、ItemDocument の Open は存在検査を保存時まで保留する。取得物の解決には `ReadProjectObject` を使い、保存と同じ参照検査を行う。
- `ResolveMenus` が循環や参照切れを確認し、`ValidateMenuTree` がイベントのスコープと空の引数を検証する。実行シーンが分かる場合は供給元も照合する。`ReloadDefinitions(SceneReloadScope::Menus)` は HUD、ポーズ、明示したルートから到達するファイル定義を再構築する。失敗時は直前の登録を維持する。表示中のファイルメニューとポーズを閉じてから再読込する。C++ の登録と供給元は保持する。
- `AssetCatalog` は素材列挙と用途の分類、`AssetOperations` は一般素材の変更、`standard::CopyStandardGroup` は標準素材の配置と失敗時の復元を担当する。Asset Browser は JSON・Lua を直接変更しない。登録ディレクトリと空でないフォルダも改名・削除できない。通常の画像などを改名しても参照元の自動更新は行わない。
- 地形の編集データと GLB 入出力は `KitWorld/Terrain` の `TerrainMesh` が担当する。Gear はブラシ操作とプレビューを担当する。
