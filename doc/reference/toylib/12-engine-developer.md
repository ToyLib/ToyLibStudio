# 第12章 Developer Mode

[機能目次](README.md) · [宣言索引](headers.md) · [RAW 教材](../../toylib/README.md)

ToyKit の UI を登録したゲームでは、ゲーム画面で **F1** を押すと、その環境で使えるショートカットを確認できます。もう一度押すと閉じます。

| キー | 操作 | 利用条件 |
| --- | --- | --- |
| F1 / F2 | ヘルプ / 音量 | 通常時も使用可 |
| F3 / F4 | 性能表示 / Debug Monitor | 開発者モード |
| F5 / F6 | デバッグ線 / コライダー表示 | 開発者モード |
| F7 / F8 | 影 / VSync | 開発者モード |
| F9 / F10 | Scene Selector / Scene Editor | 開発者モードかつ KitGear 管理中 |
| Shift + F10 | [Phase Designer Live](../../toykit/phases.md#実行時に遷移条件を確認する) | 開発者モードかつ KitGear 管理中 |

F11 と F12 は未割り当てです。

ToyKit のランチャーの **設定 → Application → 開発機能 → 開発者モード (Developer Mode)** をオンにして保存し、ゲームを起動します。**F3** で性能表示、**F4** で Debug Monitor、KitGear 管理中の ToyKit ゲームでは **F9** で [Scene Selector](../toykit/01-kit-core.md)、**F10** で Scene Editor を開けます。ビルド構成の Debug / Release とは独立した起動設定です。

統計とデバッグ描画は ToyLib の `Engine/Developer/`、ImGui のパネルとモニターは ToyKit Gear の `GearUI/` と `GearDebug/` にあります。

## 共通ログ

[ToyLib のログ関数](../../../ToyLib/include/Utils/Log.h) は SDL のアプリケーションカテゴリに出力します。
`SetLogLevel` を呼ぶまでは SDL の設定に従います。指定したレベル以上のメッセージが表示されます。

```cpp
#include "Utils/Log.h"

#include <string>

void ExampleLog(int frame, const std::string& file)
{
    toy::SetLogLevel(toy::LogLevel::Debug);
    toy::LogDebug("frame %d", frame);
    toy::Log("Loaded %s", file.c_str());
    toy::LogWarn("Using default settings");
    toy::LogError("Cannot open %s", file.c_str());
}
```

重要度は `Debug`、`Info`、`Warn`、`Error` の順です。`Log` は Info に対応します。実行時に重要度を選ぶ場合は `LogAt(level, "%s", text)` を使います。書式は printf 形式で、末尾の改行は不要です。
Windows の未処理例外、多重起動防止、コマンドライン引数の診断は標準エラー出力を使います。

## デバッグ描画

| API | 挙動 |
|---|---|
| `Application::IsDeveloperMode()` | 開発者モードの設定を取得します。 |
| `Application::SetDeveloperMode(enabled)` | 開発者モードのフラグを設定します。起動後に変更してもモニターやエディタは再構築されません。 |
| `DebugDraw::Line(a, b)` / `Ray(origin, dir, length)` | ワールド座標で線分やレイを登録します。 |
| `DebugDraw::Box(min, max)` / `Sphere(center, radius, segments)` | 軸に沿った箱や球の輪郭を登録します。 |
| `DebugDraw::Arrow(origin, dir, length)` / `Clear()` | 向きを示す矢印を登録するか、蓄積した線を消去します。 |

開発者モードを有効にして起動した後に描画を登録します。デバッグ線の表示は F5 で切り替えられます。毎フレーム登録し直す場合は、先に `Clear()` を呼びます。

[DebugDraw.h](../../../ToyLib/include/Engine/Developer/DebugDraw.h) · [DebugDrawSystem.h](../../../ToyLib/include/Engine/Developer/DebugDrawSystem.h) · [DebugDrawActor.h](../../../ToyLib/include/Engine/Developer/DebugDrawActor.h) · [DebugDrawComponent.h](../../../ToyLib/include/Engine/Developer/DebugDrawComponent.h)

## 統計とコライダー表示

| API | 挙動 |
|---|---|
| `Application::GetDebugStats()` | ミリ秒単位の各処理時間など、デバッグ統計を参照します。 |
| `DebugMonitor::SetEnabled(enabled)` | 非表示から有効にすると Compact で始まります。`IsEnabled()` で表示中か、`IsProfilerVisible()` で詳細表示中かを確認できます。 |
| `DebugMonitor::SetDetailsEnabled(enabled)` | F4 の詳細表示を切り替えます。`IsDetailsEnabled()` で状態を確認できます。 |
| `DebugMonitor::SetCollidersVisible(visible)` | コライダーの境界表示を切り替えます。状態は `AreCollidersVisible()` で確認できます。 |
| `DebugWireframeComponent` | デバッグ表示に使うワイヤフレーム Component です。 |

`toy::kit::gear::DebugMonitor::Attach(app)` で登録すると、開発者モード有効時に `InitGame()` の後でモニターが生成されます。`toy::kit::gear::DebugMonitor::Get(app)` は未登録時、生成前、開発者モード無効時、終了処理後に `nullptr` を返します。モニターは Actor 数に含まれず、UI のポーズ中も統計を更新します。

**F3** を押すたびに **Compact → Profiler → 非表示** と切り替わります。どちらもゲーム画面内でドラッグして移動できます。性能を調べるときは、まず F4 やエディタの別ウィンドウを閉じてください。

- **Compact** は平滑化した FPS、直近 180 フレームの実測 FPS グラフ、Frame・Update・Render と描画回数を表示します。
- **Profiler** は CPU の時間、FPS の最小・最大値、Actor 数と描画回数を表示します。**Update breakdown** で更新内訳、**Draw breakdown** で影・キュー・Capture・RTT の件数を確認できます。
- **GPU** の **GPU profiling** で非同期計測を始めます。初期状態は OFF です。対応環境では **Details** でパス別計測を切り替えられます。F3 を閉じると GPU 計測が停止し、次回は新しい FPS 履歴で始まります。

| Profiler の表示 | 読み方 |
|---|---|
| Frame | 実測のフレーム間隔。入力や FPS 制限の待ち時間も含みます |
| Update total | ゲーム、物理、Actor、サウンドなどの CPU 更新時間 |
| Render CPU / Render wait | ゲームの Draw からレンダラーが計測した提示・同期待ちを除いた時間と、その待ち時間 |
| FPS limiter | 目標 FPS を守るために待った時間 |
| Developer UI | 開発 UI の構築と、別ウィンドウの描画・提示を含む CPU 時間 |
| of which windows | Developer UI のうち別ウィンドウに使った時間。二重に加算しません |

`Application::GetCompletedFrameStats()` は、前の更新開始から今回の更新開始までの完了した区間を返します。F3 はこの区間の CPU 統計を約 0.25 秒ごとに表示します。入力など表にない処理もあるため、各項目の合計と Frame には差が出ます。ゲーム画面上の ImGui 描画コマンド発行は Render CPU に含まれます。

**F4** は状態確認用の Debug Monitor です。`editorWindow` が有効なら独立した別ウィンドウで開き、無効な場合や初期化に失敗した場合はゲーム内に表示します。F4 を開閉しても F3 の履歴と GPU 計測には影響しません。初期タブは **Main** で、起動中は前回の選択を保持します。

- **Main** では Actor 数と Collider 数を確認できます。VSync（F8）、コライダー表示（F6）、デバッグ線（F5）、影（F7）はチェックボックスでも切り替えられます。変更は設定ファイルには保存されません。
- **Assets** には[種類別の保持件数とキャッシュ統計](03-asset.md#f4-の-assets)を表示します。選択中だけ約 0.25 秒間隔で集計します。
- **Audio** では [OpenAL の状態、楽曲と再生中の音源数](10-audio.md#f4-の-audio-タブ)を確認できます。
- **Input** では[入力の配信先](02-engine-runtime.md#入力)、UI による占有、テキスト入力、押下中のキー、マウス座標と移動量・ホイール、パッド名、スティック、トリガー、論理ボタンの状態と割り当てを確認できます。キーボードを UI が取得している間はキー名を表示しません。パッドの図と数値はデッドゾーン補正後の値です。
- **Actors** では ActorManager に登録した個体を ID・型名・Component 名で検索し、状態や追加保留で絞り込めます。行を開くと位置、回転、スケール、Component の更新順と入力・更新の停止状態を確認できます。選択中だけ集計します。追加保留と破棄予約はフレーム末に解消されるため通常は 0 件です。シーンが直接所有する StandaloneActor は対象外です。
- **UI** では最前面から順に、フォーカス、深度、モーダル、ゲーム停止設定、論理座標の矩形、開閉状態を確認できます。バーは全閉で 0、全開で 1 です。入力を手放した退場中の画面は Closing に分けて表示します。Input captured は直近の入力配信結果なので、モーダルを閉じたフレームでも Yes になります。
- **Camera** の [Camera Preview](04-camera.md) で現在の視野を俯瞰図と側面図で確認します。
- **Animation** の [Skeleton Preview](02-engine-runtime.md) で選んだメッシュの骨格を確認します。両プレビューとも初期状態でオンです。
- **Particle** の [Emitter](05-graphics.md) で放出状態とバッファ容量を確認します。Capacity は生存数ではありません。
- **Physics** では Collider の登録数、有効・無効、Trigger、地形のポリゴン数とグリッド寸法を確認できます。登録番号、所有 Actor の ID・型、フラグ名で検索し、Touching を選ぶと接触相手のある個体に絞れます。行を開くと相手の登録番号と所有 Actor を表示します。
  - Collision はルールに一致した候補ペア、半径判定を通過して OBB を調べた回数、接触判定の成立回数、押し戻しの実行回数です。移動後の再判定を含むので、重複を除く接触先一覧とは件数が異なる場合があります。
  - Queries は Raycast と壁判定、球検索、接地検索、視野検索の呼び出し回数です。足元の複数点サンプルは 1 回とし、地形単独の検索と視野内部の遮蔽判定は含みません。フレーム開始時にカウンターをリセットし、一覧はタブを開いている間だけ作成します。

`DebugStats::DeltaTimeMs` と `FPS` は実際のフレーム間隔から算出します。ゲーム更新には従来どおり最大 25 ms の時間刻みを使用します。

[Application.h](../../../ToyLib/include/Engine/Core/Application.h) · [DebugStats.h](../../../ToyLib/include/Engine/Developer/DebugStats.h) · [DebugMonitor.h](../../../ToyKitGear/include/GearDebug/DebugMonitor.h) · [DebugWireframeComponent.h](../../../ToyLib/include/Engine/Developer/DebugWireframeComponent.h)

### GPU 時間の読み方

**GPU Frame** は Vulkan では Upload（転送がない場合は Compute）記録直前から、OpenGL では最初の描画直前から、最後の描画区間が閉じるまでの GPU 時刻差です。画面の提示待ちや GL の描画前の更新は含みません。CPU の Render と並行するため、両者の合計から FPS は求められません。F3 自体の描画は Overlay に含まれます。

- **Frame** は計測対象の描画番号、**Delay** は統計を取得した時点での遅れ（描画フレーム数）です。結果は非同期で届き、初回取得後は約 0.25 秒ごとに表示を更新します。**Missed** は空き枠や結果がなく計測できなかった回数です。
- **Upload** は Vulkan の通常フレームで一括転送があるときだけ表示します。GPU のコピーと画像遷移が対象です。文字画像生成、CPU からのメモリコピー、初期化や読み戻しに伴う単発転送は含みません。M4 Pro の KosmicKrisp では Upload の両端が同じタイムスタンプになるため、個別の GPU 時間は unresolved と表示されます。
- **GPU passes** には実行した区間だけが並びます。Capture と Post の添字は 0 始まりです。32 区間を超えた分は omitted と表示します。全体時間には引き続き含まれます。**unresolved** は開始と終了が同じ値で、個別の所要時間を判別できなかったことを示します。
- KosmicKrisp では転送と Compute の個別タイムスタンプが後続パスの計測を乱すため、両方とも GPU Frame にだけ含めます。時刻の順序が崩れたサンプルは欠測として数え、直前の正常値を保持します。
- **Grouped by render target** が出る環境では同一描画区間をまとめます。例えば Scene + UI には背景から外部 Overlay までが含まれます。ポスト有効時は Scene と Post + UI に分かれます。GPU の並列実行や区間の隙間があるため各行の合計と全体は異なる場合があります。
- **Frame timer only** は全体の経過時間だけが取得できる環境です。**GPU timing unavailable** は対応するタイマーがありません。

ゲームからは `IRenderer::SetGpuProfileMode` に `toy::GpuProfileMode::Off`、`Frame`、`Passes` のいずれかを指定します。`GetGpuProfile()` の `mode` は実際のモード、`latest.frame` が 0 なら結果待ちです。保存するときは結果をコピーしてください。[計測仕様と検証記録](../../development/roadmap/gpu-profiling.md)

## 使用例

開発者モードを有効にして起動したゲームで、Actor の前方を矢印で表示します。毎フレーム描く場合は、呼び出し側でフレームの先頭に一度だけ線を消去します。

```cpp
#include "ToyLib.h"

void DrawForward(const toy::Actor& actor)
{
    toy::DebugDraw::Arrow(actor.GetPosition(), actor.GetForward(), 2.0f);
}
```

## ImGui の開発用パネル

GameApp は一覧と `--game` で同じ[作品ごとの開発機能](../../setup/launcher.md#作品ごとの開発機能)を使います。StarRelay は開発 UI を登録しません。独自の起動処理では `app.Initialize()` の前に必要な機能を登録します。

| 使う機能 | 登録方法 |
|---|---|
| 自作パネル、F1・F2 | `toy::kit::gear::ImGuiSystem::Attach(app);` |
| F3・F4 とデバッグ操作 | `toy::kit::gear::DebugMonitor::Attach(app);` |
| F9・F10 のシーン編集 | [SceneViewer](../../../ToyKitGear/include/GearEditor/SceneViewer.h) の `toy::kit::gear::SceneViewer::Attach(app, flow);` |

`GameApplication` では `flow` に `app.GetGameFlow()` を渡します。独自の GameFlow を使う場合は、そのフローを破棄する前に `flow.Shutdown()` を呼んでください。シーンを解放する前に一覧と編集セッションが閉じます。GameFlow のない ToyLib アプリには F9・F10 を登録しません。

DebugMonitor と SceneViewer はそれぞれ必要な ImGuiSystem を取り付けます。同一アプリでは UI を共有するので、両方を使うときも ImGuiSystem の個別登録は不要です。F9・F10 は開発者モードで KitGear 管理下のシーンに使えます。

自作パネルだけなら `GearUI`、F3・F4 には `GearDebug`、シーン編集には `GearEditor` をリンクします。Debug と Editor はそれぞれ GearUI を依存先に含みます。[ビルド構成](../../development/architecture/toylib-toykit.md#cmake-のビルド単位)も参照してください。ToyLib 単体でも `DebugStats` の収集と `DebugDraw` を利用できます。

[ImGuiSystem.h](../../../ToyKitGear/include/GearUI/ImGuiSystem.h) の `RegisterPanel()` に描画処理を登録します。返されたハンドルをパネルの所有者が保持し、閉じるときに `reset()` します。最後のハンドルを破棄すると登録が解除されます。

```cpp
#include "ToyLib.h"
#include "GearUI/ImGuiSystem.h"
#include <imgui.h>

class StatsPanel
{
public:
    void Open(toy::Application& app)
    {
        auto* gui = toy::kit::gear::ImGuiSystem::Get(app);
        if (!gui) return;
        mPanel = gui->RegisterPanel([&app]
        {
            if (ImGui::Begin("Frame stats"))
                ImGui::Text("%.1f FPS", app.GetDebugStats().FPS);
            ImGui::End();
        });
    }

    void Close() { mPanel.reset(); }

private:
    toy::kit::gear::ImGuiSystem::PanelHandle mPanel;
};
```

- 登録・解除はメインスレッドで行います。コールバックが参照するオブジェクトを破棄する前に登録を解除してください。
- `ImGuiSystem` が入力処理の開始時に必要な描画先を初期化し、ゲーム更新後に全パネルを登録順に描画します。描画中に追加したパネルは次のフレームから表示されます。
- パネルの登録だけではゲームを停止せず、入力も遮断しません。`WantsMouse()` と `WantsKeyboard()` は直前のフレームで ImGui が入力を必要としていたかを返します。モーダル画面の一時停止や入力制御には既存の `UIStack` を使います。
- ゲーム画面内に表示するパネルは[ゲームの仮想解像度](01-engine-core.md#ゲームごとの仮想解像度)から独立した 1280×720 基準で配置します。マウス位置と描画倍率は同じ `UIScaleInfo` から計算します。ゲーム内では OpenGL 3 または Vulkan 用の Dear ImGui 公式バックエンドが、通常 UI とフェードの後に直接描画します。ランチャーは引き続き SDL Renderer を使用します。
- パネルのコールバックはゲーム更新後、シーンの描画前に実行されます。F3 の Render 時間には ImGui の描画コマンド発行が含まれます。パネルのレイアウト計算は Render の計測開始前に行います。
- Vulkan ではリサイズや VSync 切り替えに伴いスワップチェーンが再作成されると、次のパネル描画時にパイプラインを更新します。最後のパネルを閉じる際は GPU の処理完了を待ってリソースを解放します。

## エディタを別ウィンドウで開く

別ウィンドウが標準です。ToyKit のランチャーの **設定 → Application → 開発機能** にある「エディタを別ウィンドウで開く」で切り替えるか、ゲーム起動前に `Game/Settings/System/Application_Settings.json` の `developerMode` を設定します。旧キー `debug` は `developerMode` に置き換えてください。

```json
{
  "developerMode": {
    "enabled": true,
    "editorWindow": true,
    "sourceEditor": "VS Code"
  }
}
```

- `sourceEditor` は Phase Designer Live の発火元を開く IDE です。macOS では Xcode（既定）、VS Code、Cursor、その他の環境では VS Code（既定）、Cursor を選べます。Xcode は `xed`、VS Code と Cursor は各アプリの URL ハンドラを使用します。
- `editorWindow` を false にすると従来どおりゲーム画面内に表示します。`enabled` が false の場合はどちらの表示方式でもゲーム内の開発機能は無効です。
- OniTaiji では **F10** で Scene Editor を開閉します。画面内表示では右上に開きます。タイトルバーをドラッグして移動でき、右下の角でサイズを変更できます。タイトル画面を含む全シーンで **Layout** が最初に開き、一時停止します。**Stage** で地形、**Layout** で配置、**Environment** で環境、**[HUD](../toykit/08-kit-hud.md)** で画面上の表示枠を編集します。JSON がない場合もその場で編集を始められます。
- Environment に移っても注視位置と配置の下書きを保ちます。**Play** でゲームのカメラと配置に戻り、**Pause** で下書きを再表示します。
- 閉じると未保存の配置と環境の変更は破棄されます。Stage と Layout は同じ下書きと `Layout.json` を共有します。保存や再読み込みでシーンを再起動する前に、必要な環境変更を Environment の **Save** で保存してください。
- **F10** で Scene Editor を開いている間は、ゲーム画面の外周に赤い枠が表示されます。Tab でパネルを隠したときや別ウィンドウで編集するときも表示され、エディタを閉じると消えます。
- Object Designer、Particle Designer、Character Designer、Terrain Designer では **F10** で操作パネルの表示を切り替えます。別ウィンドウを × で閉じた後も、プレビューで **F10** を押すか **Controls (F10)** をクリックすると再表示できます。
- 画面内表示の Scene Editor と上記の Designer では **Tab** で操作パネルを隠し、もう一度押すと戻せます。Scene Editor の **Layout** と **HUD** ではガイドを残し、Top View の配置点や HUD の枠・ハンドルを引き続き操作できます。各 Designer ではグリッド、軸、選択枠なども一緒に隠れます。別ウィンドウ表示中、文字入力中、ポップアップ表示中は **Tab** では切り替わりません。
- エディタや外部 Debug Monitor にフォーカスがある間は F3・F4・F9・F10・Shift + F10 だけを配信します。`InputState::ShortcutShift()` で修飾キーを判定し、Shift 単独のゲーム入力は抑止します。ゲームパッドは診断用の表示を更新します。エディタのマウス座標はウィンドウ内の論理座標で扱います。
- 別ウィンドウはゲーム本体を表示しているディスプレイの DPI 設定に合わせて開きます。異なる表示倍率のディスプレイへ移動すると、移動先の倍率に合わせて UI とマウス座標を調整します。
- `RegisterEditorPanel(title, draw, close)` で登録したツールは、別ウィンドウ時に専用の ImGui コンテキストと SDL Renderer を使用します。ゲーム側の OpenGL / Vulkan に依存しません。初期化できない場合はゲーム画面内表示に戻ります。

## Environment Editor

KitGear 管理中のゲームを開発者モードで起動し、**F10** で Scene Editor を開いて **Environment** タブを選びます。別のシーンを編集するときは **F9** で Scene Selector を開き、移動先で再び **F10 → Environment** を選びます。

[EnvironmentEditor](../../../ToyKitGear/include/GearEditor/Environment/EnvironmentEditor.h) は SceneViewer の編集中だけ存在します。Environment タブを開くと `IScene::EnsureEnvironment()` から編集対象を取得します。

ToyKit の [SceneEnvironment](../../../ToyKit/include/KitScene/Environment/SceneEnvironment.h) は天候や照明などの環境設定を管理します。シーン ID を指定すると、`KitGear/Scenes/<ID>/Environment.json` があれば自動で読み込みます。[Field](../../../Game/OniTaiji/KitGear/Scenes/Field/Environment.json) と [SnowField](../../../Game/OniTaiji/KitGear/Scenes/Snow/Environment.json) が設定例です。読み込みに失敗した場合は false が返ります。実行中は Application の EnvironmentSystem から天候を変更できます。

- **Time & weather** は停止時の時刻と天候から編集できます。保存対象の開始時刻と天候も併記します。変更した項目だけが下書きに反映されるので、照明だけを保存してもフェーズの天候や進行中の時刻は書き込まれません。表示中の値をそのまま使うには「現在時刻を開始時刻にする」「現在の天候を基本設定にする」を押してから保存します。
- 通常の保存先はシーンの基本設定（Default の `Environment.json`）です。ゲーム中に別のプリセットが適用されていても、F10 ではまず Default を編集します。エディタ内で明示的に別のプリセットを選ぶと、そのプリセットが保存対象になります。`Phases.json` は変更しません。
- **Play** または **F10** で再開すると、フェーズ固有の天候・時刻が指定された項目はそちらを優先します。時刻の補間中に停止した場合は、停止時点から残りの補間を続けます。再生中の Start は保存する開始時刻です。Running を外すと時計の自動進行だけが止まります。
- **Fog distance** で霧の開始距離と基準終了距離を指定します。終了距離は **Distance scale × 天候係数 × 基準終了距離** で計算し、**Effective range** に表示します。開始距離は変わりません。終了距離が開始距離以下になる場合は、開始距離をわずかに上回る値に補正します。
- **Distance scale** は 0.1〜5 倍です。**Sky** が Weather で **Weather fog** がオンの場合に限り、SIMPLE 1.2、CLEAR 1、CLOUDY 0.8、RAIN 0.6、STORM 0.3、SNOW 0.4 の係数を使います。例えば雨天で倍率 2、基準終了距離 200 なら 2 × 0.6 × 200 = 240 です。
- **Save** で Environment.json の `fog.distanceScale` と `fog.weatherEnabled` に保存します。省略時は倍率 1、天候補正オフです。`fog.far` は補正前の値を保持します。
- **Sky** で空を選択します。Weather は初期設定で天候と照明を連動させ、[Space](07-environment.md#宇宙の背景) は全天球に星と星雲を描きます。None は空を描画しません。どの空でも **Manual lighting & fog → Lighting** で **Manual** を選ぶと照明と霧色を指定できます。**Overlay** は Weather と None で雨や雪などの画面効果を切り替えます。
- **Add point light** または **Add spot light** で固定光源を追加します。Spot の Position と Target はワールド座標です。**Light guides** をオンにして編集対象を展開すると光の範囲を確認できます。移動する物体の照明は [Object Designer](../../toykit/designers/object.md) で設定します。
- 登録数に上限はありません。固定・動的光源のうち、カメラからの距離を半径で割った値が小さい順に最大16灯を描画します。同点では登録順を優先します。停止中の光源や強度・半径が0の光源は枠を使いません。**Selected** は現在のカメラで選ばれた数です。Dynamic は読み取り専用です。
- シーン ID があれば **Save** で標準の JSON を新規作成できます。**Save As...** には別のシーン ID を入力します。[保存先とコード設定](../../toykit/field.md#シーン-id-と保存先)も参照してください。
- **Save** はパネル上部のファイルに保存します。実行用にコピーされた Assets を使用している場合は、再ビルド前に変更した JSON をソース側に反映してください。外部変更を検出すると保存を中止します。**Reload** はディスクから再読込し、**Reset** は最後に読み込みまたは保存した状態へ戻します。どちらも未保存の変更を破棄します。

### BGM

**F10 → Audio → BGM** でシーン開始時の音楽を設定します。**Music** を開くたびに、ゲームの `KitGear/BGM/` 以下にある Ogg Vorbis（`.ogg`）のファイルをサブフォルダーも含めて一覧にします。

| Mode | シーン開始時の動作 |
|---|---|
| Play | 選んだ曲をループ再生。同じ曲が再生中ならその位置を保ち、音量を更新 |
| Stop | シーンの曲を停止 |
| Continue | 直前の曲と音量を継続。停止中なら無音のまま |

**Volume** は F2 の BGM 音量に掛ける倍率です。**Fade In (sec)** は新しく再生を始めるときに音量を上げる秒数です。0 ならすぐに指定音量になります。

**Preview** で選択した曲を先頭から試聴できます。試聴中は Volume の変更をすぐに反映します。**Stop**、タブ切り替え、エディタを閉じる操作で元の曲の続きに戻ります。**Save** でシーンに反映します。

`mode` の省略時は `Continue` です。`Stop` と `Continue` はモードだけで指定できます。たとえば停止する場合は `{"mode":"Stop"}` です。`Play` は `file` も必要です。`volume` は省略時に 1、`fadeInSec` は 0 になります。保存時は固定の既定値を省きます。モードを切り替えても、選択済みの曲や調整した値は保持されます。

以下は [Field](../../../Game/OniTaiji/KitGear/Scenes/Field/Audio.json) の設定例です。シーン開始時に [SceneAudioDocument](../../../ToyKit/include/KitScene/Audio/SceneAudioDocument.h) が `Audio.json` を読み込み、`SceneAudio` がその設定を再生に反映します。ファイルがなければ直前の曲を継続します。環境プリセットを切り替えても曲は変わりません。

```json
{
  "mode": "Play",
  "file": "Definitions/BGM/Theme/MainTheme.ogg",
  "volume": 0.12,
  "fadeInSec": 1.0
}
```

### Post Effect

Stage の **Post Effect** で Stage 0 → Stage 1 の順に画面効果を設定します。`None` の段はスキップします。**Swap Stages** は順序を入れ替えて両段を先頭から再生し、**Clear** は両段を無効にします。

- **Animate** がオフなら Intensity で強度を固定します。オンにすると Start から End まで Duration 秒かけて直線的に変化します。強度は 0〜1 です。
- **Loop** がオフなら End で停止します。オンなら先頭に戻って繰り返します。さらに **Ping Pong** をオンにすると往復します。Duration は片道の秒数です。
- 設定を変更した段は先頭から再生します。段ごとの **Play** は先頭から再生、**Stop** は現在値で停止、**Reset** は開始値に戻して停止します。Stage でのプレビューはゲームの再生位置に影響しません。
- 再生はシーンの更新時間に従い、ゲーム内時計の Running や Time scale には影響されません。Stage の保存先は `Layout.json` です。再生位置と停止状態は保存しません。

[タイトル画面の設定](../../../Game/OniTaiji/KitGear/Scenes/Title/Layout.json) では背景の一枚絵をそのまま表示します。次の例では CRT を固定し、10 秒で白黒からカラーに戻します。

```json
{
  "postEffect": {
    "stage0": { "type": "CRT", "intensity": 1.0 },
    "stage1": {
      "type": "Grayscale",
      "animation": {
        "start": 1.0, "end": 0.0, "duration": 10.0,
        "loop": false, "pingPong": false
      }
    }
  }
}
```

`Layout.json` に `postEffect` がなければ両段とも無効です。指定する場合は両段を記述し、各段に固定値の `intensity` または正の秒数を持つ `animation` を設定します。

### エディタの保存前バックアップ

JSON を上書きするとき、保存先と同じフォルダに変更前のファイルをそのままコピーします。例えば `Environment.json.bak01`、`Environment.json.bak02` の順に、01 から最初の空き番号を使います。自動削除はありません。バックアップを作れない場合、元の JSON は上書きしません。

復元するときは、戻したいバックアップを元の JSON 名でコピーし、エディタの **Reload** で読み直します。
