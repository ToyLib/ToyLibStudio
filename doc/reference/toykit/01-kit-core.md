# 第1章 KitCore

[ToyKit API リファレンス目次](README.md)

`GameFlow` が現在のシーンを所有し、入力・更新・遷移を管理します。`IScene` の派生クラスでシーンごとの構成と振る舞いを定義します。

## 作品のパス

[ProjectPaths](../../../ToyKit/include/KitCore/Project/ProjectPaths.h) は作品のルートと標準素材を扱います。

| 操作 | 役割 |
|---|---|
| `ProjectPaths::Mount(assets, game)` | 作品の Assets、ToyKit 標準素材、実行ファイル側の ProjectShaders を登録します。KitGear の設定は読みません。 |
| `ProjectPaths::Base(assets)` | Assets の親ディレクトリを返します。作品固有の Lua はこの下の Scripts に置きます。 |
| `IScene::Paths()` | シーンの初期化時に確定した定義パスを返します。コピーしても同じ設定を共有します。 |
| `DefinitionPaths(assets).Resolve(DefinitionPaths::Standard)` | 登録済みの標準素材ルートを返します。未マウント時は空です。 |
| `DefinitionPaths(game, config).Mount(assets)` | 作品が渡した定義ルートとフォルダーの割り当てを登録します。 |
| `game_entry::ProjectData::Mount(assets, game)` | 標準のマウントに加え、作品の KitGear 設定に従って編集用のパスを登録します。 |

`GameApplication` は既定で `ProjectPaths::Mount` を使います。KitGear を使用する作品は、[Entry.h](../../../Game/OniTaiji/Entry.h) で `inline constexpr auto& ProjectMount = game_entry::ProjectData::Mount;` を宣言し、[コンストラクタ](../../../Game/OniTaiji/src/GameApp.cpp)の第3引数に `ProjectMount` を指定します。この場合のみ `KitGear/GameFlow.json` が開始シーンの指定に優先します。ランチャーでの起動と作品の直接生成で同じ指定を使います。

## F9 でシーンを選択する

KitGear 管理中のゲームを Gear フル構成かつ開発者モードで起動し、**F9** を押すと、ゲームを一時停止して **Scene Selector** を開きます。登録順に並んだシーンをクリックすると、通常のフェードを経て移動します。**Reload Current** は現在のシーンを作り直します。**F9** または **Esc** で閉じます。遷移中は開けません。

シーン名の右の **フェーズ** から開始フェーズを選べます。上下キーで選択、右キーでフェーズ一覧、左キーでシーン一覧、Enter で決定します。現在のシーンを選んで Enter を押すと再読み込みします。未保存の編集を破棄する確認では、初期選択はキャンセルです。

フェーズを指定するとシーンを作り直し、そのフェーズから開始します。前のフェーズの進行状況は再現せず、保存済みの `initial` も変更しません。現在のシーンは実行中の定義、ほかのシーンは登録 ID に対応する `Phases.json` を参照します。C++ だけで定義したフェーズは、対象シーンに入ってから F9 で選べます。

[OniTaiji の GameApp](../../../Game/OniTaiji/src/GameApp.cpp) は `ConfigureGame` で各シーンを登録し、[Game Flow Designer](../../toykit/designers/flow.md) で作成した `KitGear/GameFlow.json` から初期シーンと遷移先を読み込みます。登録と通常の遷移は開発者モードがオフでも使えます。既存の `unique_ptr` を渡す方法も使えますが、F9 の移動先には明示登録と自動登録で確定した IDが並びます。登録 ID は `DefinitionPaths::ValidId` で検証します。

[Studio の起動処理](../../../Studio/Launcher/SceneSetup.h) は開始シーンを選択します。シーンフォルダの作成は行いません。`SceneCatalog(paths, flow.RegisteredSceneIDs()).ids` は登録 ID、フローのノード、保存済みフォルダをまとめた候補です。実際の移動には `GameFlow::HasScene` で登録を確認します。[専用クラスの追加手順](../../toykit/designers/flow.md#専用クラスのシーンをフローに追加する) も参照してください。

`ConfigureGame` では `ProjectDefinitions().Items()` で読み取り専用のカタログを取得できます。同一の起動中は共有されます。所持数は作品側の `Inventory` に保持し、`SetDefaultFlowScene<Scene>(args...)` でシーン ID に続くコンストラクタ引数として渡せます。

`GameApplication::SetInitialSceneSelector` に登録した関数は、`ConfigureGame` の後に一度だけ呼ばれます。戻り値の登録 ID が有効で、フロー定義がある場合はその定義にも含まれていれば、今回だけそのシーンから始まります。それ以外は通常の開始シーンを使います。フロー定義が必須の作品では、この指定を使う場合も定義が必要です。

`SetInitialSceneSelector(select, phase)` の第 2 引数に開始フェーズを指定できます。選択したシーンが採用されたときだけ適用されます。`GameFlow::SetInitialScene(id, phase)` でも同様に、空でないフェーズを渡すと F9 の直接開始と同じく `PreparePhaseStart` が呼ばれます。省略時はシーン既定の開始処理を使います。

F10 の編集中に移動や再読み込みを選ぶと、下書きを破棄する前に確認が出ます。**Cancel** で確認を取り消すと下書きは残ります。**Esc** で一覧を閉じ、編集画面に戻って保存してください。**Discard and continue** は遷移予約が成立した時点で編集を終了します。

## シーンの構築と遷移

### RequestChange と EmitSignal の使い分け

- `RequestChange("Field")` は **シーン ID** を直接指定します。フローの接続に関係なく、常に同じシーンへ移動したい処理に使います。
- `EmitSignal("OniTaiji.Started")` は登録済みのイベントをキューに入れます。通常の Slot に通知し、フェーズの条件を先に判定します。フェーズが遷移しなければシーンの遷移表を調べます。

`RequestChange` は遷移予約の成否を返します。`EmitSignal` に戻り値はありません。[タイトル画面での使用例](../../toykit/designers/flow.md#requestchange-と-emitsignal-の使い分け) も参照してください。

### API 一覧

| API | 挙動 |
|---|---|
| `RegisterScene<Scene>(id)` | シーンを ID で登録します。生成に引数が必要な場合は `RegisterScene(id, factory)` を使います。空の ID、重複、空の生成関数は拒否します。 |
| `SetInitialScene(id)` / `RequestChange(id)` | 登録した ID で起動・遷移します。未登録の場合は false を返し、現在のシーンと予約を維持します。 |
| `EmitSignal(name, payload)` | イベントを発行します。未登録名や不正な値は例外になります。 |
| `GameFlow(app)` / `SetInitialScene(scene)` | アプリケーションにフローを結び付け、最初のシーンを初期化してフェードインします。初期シーンの設定は起動時の1回です。 |
| `GameFlow::ProcessInput(input)` / `Update(deltaTime)` | `Application` の対応するフックから呼びます。通常状態ではシーンに処理を転送し、遷移中はフェードと切り替えを進めます。 |
| `RequestChange(next)` | 次のシーンへのフェード付き遷移を予約します。複数の要求は最後の行き先を使い、進行中の暗転は維持します。`nullptr` は無視されます。 |
| `GameFlow::Shutdown()` | ポーズメニューを閉じて破棄を予約し、遷移予約を取り消して現在のシーンを一度だけ終了します。 |
| `IScene::DefineEnvironment()` / `DefineWorld()` / `SpawnCharacters()` / `DefineUI()` | シーン開始時にこの順に呼ぶ構築フックです。必要なフェーズをオーバーライドします。 |
| `IScene::SetEnvironment(EnvironmentDesc)` / `SetAudio(SceneAudioDesc)` | `DefineEnvironment()` 内で個別に指定する protected 関数です。指定した設定は Gear で編集できません。未指定の設定だけフック終了後に対応する JSON から読み込みます。 |
| [`EnvironmentDesc`](../../../ToyKit/include/KitScene/Environment/EnvironmentDesc.h) | `time`（TimeDesc）、`weather`（WeatherDesc）、`lighting`（LightingDesc）、`fog`（FogDesc）を個別に設定します。`sky`、`space`、`particles` は独立しています。点光源・スポットライトは `lighting.localLights`、倍率を適用する前の霧は `fog.base` です。 |
| `IScene::SetHudLayout(HudLayoutDesc)` | `DefineUI()` 内で呼ぶ protected 関数です。指定時は初回・再読込・診断に同じ C++ 定義を使い、Gear の HUD 編集を無効にします。省略時は JSON を読み込みます。 |
| `IScene::SetLayout(SceneLayoutDesc)` | `DefineWorld()` 内で初期配置を渡す protected 関数です。既存の Layout.json は無視し、Gear の Stage・Layout 編集を無効にします。JSON と共通の検証に失敗した場合は配置を適用せず、`LayoutBlocked()` が true になります。`CheckScene()` で理由を確認できます。`SetLayout()` を呼ばなかった場合だけファイルを読み込みます。[StarRelay の例](../../../Game/StarRelay/Scenes/RunScene.cpp) |
| `IScene::PlacePrimitive(desc, position, rotation, scale, shadow)` / `SceneStage::PlacePrimitive` | `PrimitiveDesc` に形状・色・描画モードを指定。位置・回転・倍率・影の既定値は原点・無回転・1・有効です。表示専用の `Actor*` を返し、寸法不正や描画環境がない場合は nullptr。[配置例](../../toykit/field.md#基本図形で目印を置く) |
| `IScene::AddCube(position, size, color)` / `IScene::AddSphere(position, radius, color)` | 立方体と球を配置します。位置と RGB は Vector3、辺の長さと半径は float です。 |
| `IScene::GetSceneLayoutDesc()` | C++ と JSON のどちらでも、適用中の配置を参照します。配置がなければ nullptr を返します。 |
| `IScene::Editing().Layout()` | ファイル用の文書を参照します。初回保存前は isNew が true です。C++ 定義、ID なし、読み込み失敗時は nullptr を返します。 |
| `IScene::CreateActor<T>(args...)` | `ActorManager` に生成を依頼し、シーンの終了処理に `ActorHandle` を登録します。 |
| `IScene::UnloadScene()` | シーン独自の終了処理を行います。続いて、登録された Actor の破棄が予約されます。 |

通常の遷移では、暗転中に旧シーンを終了し、次の更新で新シーンを構築します。ゲーム終了時は `Application::ShutdownGame()` から `GameFlow::Shutdown()` を呼び、その後でフローを破棄します。Prefab と Agent はシーンメンバーなどで所有します。

### シーンの状態と通知

`CurrentScene()` は現在のシーンを借用するポインタです。シーンがないときは `nullptr` を返します。`CurrentRegisteredID()` は登録時の名前を返します。たとえば `Room` を `Lobby` として登録した場合、生成後の `GetSceneID()`、再開、イベント、配置の読み書きにはすべて `Lobby` を使います。直接生成する場合は `IScene("Room")` で ID を指定できます。直接渡したシーンとシーン不在時の登録 ID は空です。

`CanRequestChange()` は初期化中や遷移予約の上書きが可能な期間も真になります。行き先の登録は `HasScene(id)` で確認できます。操作や再開には、フェードが終わり次の予約がないことを示す `IsSceneReady()` を使います。

`SubscribeSceneEvents(handler)` は次の `GameFlow::SceneEvent` を同期的に通知します。

| 通知 | タイミング |
|---|---|
| `ChangeAccepted` | 最初の遷移予約が成立し、旧シーンがまだ有効な時点。失敗時と予約の上書き時には通知しません。 |
| `Ready` | 初回を含むフェードイン完了時。初期化中に次の遷移が決まったシーンは対象外です。 |
| `Shutdown` | 新しい遷移を禁止した後、現在のシーンを解放する前に一度だけ通知します。 |

購読側は戻り値を保持し、参照しているオブジェクトの破棄前に解放します。通知中も解除できます。通知中の追加登録やフローの再入は避けてください。シーンへの参照は遷移予約または終了の通知で手放します。

[GameFlow.h](../../../ToyKit/include/KitCore/Flow/GameFlow.h) · [IScene.h](../../../ToyKit/include/KitScene/IScene.h)

## メニュー、ポーズと状態遷移

| API | 挙動 |
|---|---|
| `IScene::RegisterMenu(desc, handler = {})` | シーンにメニュー定義を登録します。EmitEvent の決定時は ID とイベント名を同期通知します。 |
| `IScene::PartyMembers()` | 活動中のプレイヤーと仲間を順に TargetHandle で返します。決定時には現在の一覧から対象を確認します。 |
| `IScene::RefreshDetailMenu(id, message)` | 開いている詳細一覧の内容を再取得し、選択を維持して結果を表示します。 |
| `IScene::RequireMenu(id)` | シーンで使うファイルメニューを子メニューまで解決し、イベントと供給元を検査します。供給元を先に登録してください。 |
| `IScene::ReloadDefinitions(SceneReloadScope::Menus)` | メニューとポーズを閉じてから実行します。失敗時は false を返し、直前の登録を保持します。 |
| `IScene::RegisterMenuProvider(id, provider, select = {})` / `MenuProviderIds()` | 動的一覧の供給元を登録し、登録済み ID を列挙します。[持ち物](../../toykit/inventory.md)を参照してください。 |
| `IScene::OpenMenu(id)` / `IsMenuOpen(id)` / `CloseMenu(id)` | ID で表示・状態確認・最前面の終了を行います。未登録ならプロジェクトのメニュー定義を読み込みます。各操作は成功または状態を bool で返します。 |
| `EnablePauseMenu(desc, handler = {})` / `IsPauseMenuOpen()` / `ClosePauseMenu()` | 共通ポーズメニューを設定し、開閉状態の確認や明示的な終了を行います。 |
| `IScene::AllowsPause()` / `GetPauseMenuItems()` | シーンでポーズ可能か、シーン固有の項目があるかを指定します。項目は再開、シーン固有、ゲーム共通の順です。 |
| `MenuDocument::Open` / `Create` / `Save` / `Delete` | ID ごとの編集、外部変更の検出、削除前の参照検査を担当します。 |
| `MenuDocument::EventNames` / `Preview` | 通知可能なイベント名と、編集中のルートから検証したメニュー一覧を返します。 |
| `MenuItemDesc::closeMenu` / `MenuAction::closeMenu` | `false` にするとメニューを維持したまま選択コールバックを実行します。 |
| `KitStateMachine<T>::Register(...)` / `Start(initial)` | 更新・入場・退場コールバックを登録し、初期状態を一度だけ開始します。 |
| `To(next)` / `Update(deltaTime)` | 遷移を予約し、次の更新の先頭で適用します。同じ状態への遷移では入退場処理を実行しません。 |
| `GetState()` / `GetTimer()` / `IsEnterFrame()` | 現在の状態、経過秒数、入場直後の最初の更新を確認します。 |

モーダルUIが入力を捕捉している間は、`GameFlow` はシーンへ入力を転送しません。ゲームの一時停止を要求するUIが開いている間は、通常状態のシーン更新も止まります。

[メニューの使用例](../../toykit/ui.md) · [MenuDesc.h](../../../ToyKit/include/KitUI/Menu/MenuDesc.h) · [PauseMenu.h](../../../ToyKit/include/KitUI/Menu/PauseMenu.h) · [KitStateMachine.h](../../../ToyKit/include/KitCore/Application/KitStateMachine.h)

## 使用例

`Application::InitGame()` から最初のシーンを設定し、その後アプリケーションの入力・更新フックから返されたフローを駆動します。終了フックでは `flow->Shutdown()` を呼びます。

```cpp
#include "ToyKit.h"

class FieldScene final : public toy::kit::IScene
{
protected:
    void DefineEnvironment() override
    {
        SetEnvironment({.time = {.hour = 9, .running = false}});
        SetAudio({.mode = toy::kit::BGMMode::Stop});
    }
};

std::unique_ptr<toy::kit::GameFlow> StartGame(toy::Application& app)
{
    auto flow = std::make_unique<toy::kit::GameFlow>(&app);
    flow->RegisterScene<FieldScene>("Field");
    flow->SetInitialScene("Field");
    return flow;
}
```

## シーン環境

`DefineEnvironment()` は粒子カタログの準備後、環境と音声のファイルを読み込む前に呼ばれます。JSON の内容を参照する処理は `DefineWorld()` 以降に置きます。環境と音声の設定元はそれぞれ `IsCodeDefined()` で確認できます。

シーンの一部を更新するには `scene.ReloadDefinitions(toy::kit::SceneReloadScope::Hud)` のように対象を指定します。未初期化、終了後、対象の設定を適用できない場合は `false` が返ります。

| SceneReloadScope | 更新範囲 | 保持するもの |
|---|---|---|
| `SpawnAssets` | 粒子、環境の粒子参照、Object、Character と依存する Projectile・Lua | 手動登録、配置済みの個体、編集原本と下書き |
| `Hud` | HUD の割り当てと配置、または C++ 定義の再適用 | バインド、読み込み失敗時の表示 |
| `Audio` | ファイル由来の音声設定と編集原本 | C++ 定義、読み込み失敗時の設定 |
| `CurrentEnvironment` | 選択中の環境プリセットと編集原本。成功時に未保存の変更を破棄 | 他のプリセット、読み込み失敗時の下書き |

配置、地形、SceneCapture、台本、フェーズ、出現難易度、環境プリセット一覧はシーンを再生成して反映します。`CanReloadScene()` で生成可否を確認し、`CreateSceneReload()` が返す新しいシーンを `GameFlow::RequestChange` に渡します。定義を読み込むのは遷移先の初期化時です。

シーンの編集は [SceneEditingSession](../../../ToyKit/include/KitScene/SceneEditingSession.h) を使います。`Editing().Layout()` が接地補正前の原本を返します。音声は `Editing().Audio()` で参照し、保存は同じセッションの `SaveAudio()` と `SaveAudioAs()` を使います。環境の編集には `Editing().Environment()` を使い、C++ で定義した環境は編集対象から外します。シーン終了時に文書は破棄されます。

`IScene::EnsureEnvironment()` はシーンに紐づく `SceneEnvironment` を返します。`Runtime().Settings()` を編集して `Runtime().Apply(true)` で開始時刻を含めて反映します。`Apply(false)` は現在時刻を維持します。プリセット切り替えには `SwitchPreset(id)` を使います。編集用の `Editing().Environment()` で `CreatePreset(id)` を使って作成した設定や、`Save()`、`Reload()` で確定した設定にも、ファイルを読み直さずに切り替えられます。ゲーム中の一時的な天候変更には `GetApp()->GetEnvironmentSystem()->SetWeather(type)` を使います。

`Environment.json` のパーティクルは、会話中も雨や雲と同じ時間で動きます。会話中に `UpdatePaused()` で個別に進める必要はありません。通常のポーズメニューでは停止します。

焚き火や噴水を専用の Actor で作る場合は、ActorManager に登録した Actor に `SetEnvironmentEffect(true)` を指定します。配下の全 Component が会話中も更新されるので、戦闘や移動を担当する Actor とは分けてください。常時更新の `SetUpdateWhilePaused(true)` と併用すると、通常のポーズ中も動きます。

`EnvironmentDesc::ResolveAutomaticLighting()` は実際に自動照明を使うかを返します。`lighting.automatic` は `std::optional<bool>` です。未指定時は空に追従し、明示した true と false は空を変えても保持します。`lighting.automatic.reset()` で未指定に戻せます。天候による霧の距離補正は照明指定から独立し、Weather 以外では設定を保持したまま停止します。

| Environment.json の項目 | 省略時 | 用途 |
|---|---|---|
| `time.restoreOnExit` | false | シーン終了時に時計を復元 |
| `lighting.automatic` | Sky が Weather の場合のみ true | 太陽、環境光、霧色を自動制御 |
| `weather.intensity` | 1 | 雨、雪、画面の霧の倍率（0〜1） |
