# 第1章 Engine Core

[機能目次](README.md) · [宣言索引](headers.md) · [RAW 教材](../../toylib/README.md)

`toy::Application` がゲームを起動し、フレームごとの入力・更新・描画を進めます。`toy::Actor` はゲーム内のオブジェクトを表し、`toy::Component` を組み合わせて移動や描画などの機能を持たせます。ゲーム側では通常、`#include "ToyLib.h"` でこの章の API を使えます。

## Application と起動アプリの選択

| API | 役割 |
|---|---|
| `CreateUserApplication(toy::LaunchMode& mode)` | ゲーム側が定義するファクトリです。起動する `Application` 派生インスタンスを `std::unique_ptr<toy::Application>` で返します。生成できない場合は `nullptr` を返します。選択を取り消した場合は `mode` を `toy::LaunchMode::Cancelled` にすると正常終了します。 |
| `TOYLIB_REGISTER_APP(AppType, ...)` | 起動アプリが固定の場合に、`CreateUserApplication(toy::LaunchMode& mode)` を定義するためのマクロです。追加引数は派生クラスのコンストラクタに渡ります。 |
| `TOYLIB_REGISTER_LAUNCHER(games)` | Studio の起動画面でゲームを選ぶマクロです（`Launcher/Launcher.h`）。`games` は `toy::GameRegistration`（起動ID、表示名、生成関数、優先度）の配列です。`--game <ID>` を指定すると、起動画面を出さずにそのゲームを起動し、終了するとアプリも終わります。 |
| `InstallUI(ui)` / `GetApplicationUI()` | 初期化前に任意の [IApplicationUI](../../../ToyLib/include/Engine/Core/IApplicationUI.h) を一度だけ渡します。所有者は Application です。未登録なら取得結果は `nullptr` です。 |
| `bool Initialize()` | SDL、レンダラー、各サブシステムを初期化し、`InitGame()` を呼びます。成功時に `true` を返します。 |
| `void RunLoop()` | 入力処理、フレーム更新、描画を繰り返します。 |
| `void Shutdown()` | `ShutdownGame()` を呼び、ゲームのデータやサブシステムを解放します。 |

ToyLib の `main()` は実行ファイル名を除く引数を `GetLaunchOptions().arguments` に渡します。Studio 側で `--game` と [`--gear`](../../setup/launcher.md#今回使う-gear-を選ぶ) を解釈します。

ToyLib の `main()` は `CreateUserApplication(toy::LaunchMode& mode)` を呼び、インスタンスの生成と初期化に成功するとメインループへ進みます。ループ終了後は `Shutdown()` を呼びます。`mode` が `toy::LaunchMode::ReturnToLauncher` の場合は、ゲームを破棄してから再びファクトリを呼びます。実行ファイルごとにファクトリを1つ定義します。

このリポジトリの `GameApp` は登録済みのゲームを `ListPriority` の昇順に一覧表示し、選択されたゲームの生成関数を呼びます。同じプロセスで一覧に戻ったときは、直前に起動したゲームを選択します。 [ゲームの起動方法](../../setup/launcher.md#起動するゲーム) · [登録](../../../Studio/RegisterGame.cpp) · [起動画面の実装](../../../Studio/Launcher/Launcher.cpp)

ゲームを追加するには、`Game/<ID>/Entry.h` を置きます。たとえば [Fermat の Entry.h](../../../Game/Fermat/Entry.h) は `game_entry::Fermat::Application` を起動クラスの型エイリアス、`DisplayName` を表示名として公開します。`ListPriority` は省略できます。未指定のゲームは指定済みのゲームより後に並び、同順位ではフォルダ名順になります。フォルダ名と名前空間の末尾は同じ C++ 識別子にしてください。CMake と Xcode は同じ生成処理を使い、ビルド時に一覧とファクトリを生成します。

開発ツールは `tools/Studio/<ID>/Entry.h` に同じ形で置くと、ランチャーの左で **ToyLib Studio** を選んだときに右の一覧に並びます（例: [ToyKit Character Designer](../../toykit/designers/character.md)）。

### ゲームごとの描画 API

Vulkan 専用にする場合は、[CoolClock](../../../Game/CoolClock/Entry.h) のように `Entry.h` の `game_entry::<ID>` 名前空間に次の宣言を加えます。

```cpp
inline constexpr bool VulkanOnly = true;
```

省略または `false` なら GL・VK 両対応です。FirstLight のように OpenGL でも CPU 計算で動く作品は両対応にします。Compute Shader の有無からは自動判定しません。

ゲーム一覧の GL・VK ボタンで指定した API は、その起動にだけ適用します。タイトルクリック、Enter、`--game <ID>` は設定ファイルの `renderer_backend` に従います。`VulkanOnly = true` のときは GL ボタンを表示せず、設定にかかわらず Vulkan を使います。次回のビルド対象の選択には影響しません。

### ゲームごとの仮想解像度

[OniTaiji の Entry.h](../../../Game/OniTaiji/Entry.h) のように、`Game/<ID>/Entry.h` の `game_entry::<ID>` 名前空間に次の定数を追加してビルドします。以下は 320×240 の例です。

```cpp
inline constexpr int VirtualWidth = 320;
inline constexpr int VirtualHeight = 240;
```

幅と高さには正の整数を指定します。省略した値は幅 1280、高さ 720 です。ランチャーでの選択と `--game` の直接起動の両方で、生成したファクトリが `Application::SetInitialVirtualResolution(width, height)` を呼び、レンダラーの初期化前に反映します。Studio 管理の有無には依存しません。独自の起動処理では `Initialize()` の前に同じ API を呼べます。

仮想解像度はゲーム UI の配置や入力の基準です。ウィンドウの大きさや 3D の描画解像度は変わりません。画面内の開発パネルには独立した 1280×720 基準の倍率を使います。

### ゲーム側でオーバーライドするフック

| フック | 用途 |
|---|---|
| `void InitGame()` | 起動時の Actor 生成やゲームデータの準備。 |
| `void ProcessInput(const InputState& input)` | ゲーム全体の入力処理。Actor 固有の入力は `OnInput()` で扱えます。 |
| `void ProcessCapturedInput(const InputState& input)` | モーダル UI が入力を占有したフレームに ProcessInput の代わりに呼ばれます。ポーズ解除など、占有中も受け付ける操作だけを実装します。 |
| `void UpdateGame(float deltaTime)` | ゲーム全体の更新。通常のフレームでは Actor の更新より先に呼ばれます。 |
| `void ShutdownGame()` | ゲーム固有の終了処理。 |

`deltaTime` の単位は秒です。レンダラーやアセット管理などのサブシステムには、`GetRenderer()`、`GetAssetManager()`、`GetInputSystem()` などでアクセスできます。返されるポインタの所有権は `Application` にあります。

[Application.h](../../../ToyLib/include/Engine/Core/Application.h) · [ApplicationEntry.h](../../../ToyLib/include/Engine/Core/ApplicationEntry.h)

`GetTimeSeconds()` は SDL 初期化からの経過秒を返します。コライダーの境界表示は `SetCollidersVisible(bool)` で変更し、`AreCollidersVisible()` で確認します。

## Actor

| API | 挙動 |
|---|---|
| `app.GetActorManager()->Create<T>(args...)` | `T(Application*, args...)` で生成し、`ActorManager` が所有します。 |
| `Actor::DestroyActor()` / `ActorManager::Destroy(actor)` | 状態を `State::Dead` に設定し、フレーム更新の終盤での破棄を予約します。 |
| `Actor::GetHandle()` / `ActorHandle::Resolve()` | 生存中は `Actor*` を返し、破棄予約以降は `nullptr` を返します。 |
| `ActorManager::GetCount()` | 追加保留中を除く登録数です。破棄予約済みの個体は回収時に減ります。 |
| `SetState(state)` / `GetState()` | Actor の状態を設定・取得します。初期状態は `Active` です。`Paused` と `Dead` では Actor の更新と入力処理がスキップされます。 |
| `SetPosition(pos)` / `SetRotation(rot)` / `SetScale(scale)` | ワールド座標の位置、クォータニオンの回転、一様スケールを設定します。各値は対応する `Get...` で取得できます。 |
| `GetWorldTransform()` / `GetRenderWorldTransform()` | 通常のワールド行列、または描画用の姿勢を合成したワールド行列を返します。必要に応じて行列を再計算します。 |
| `CreateComponent<T>(args...)` | 自身を所有 Actor として、第1引数に渡して Component を生成・登録します。 |
| `GetComponent<T>()` / `GetAllComponents<T>()` | 型に一致する最初の Component、またはすべての Component を取得します。一致する要素がなければ、それぞれ `nullptr`、空の配列を返します。 |
| `RemoveComponent(component)` | 配信対象から即座に外します。走査中は最外の走査後に破棄し、追加分もその時点で公開します。 |

Actor 固有の処理は `OnUpdate(float deltaTime)` と `OnInput(const InputState& state)` に記述します。フレーム更新は Actor 固有処理、Component 更新、必要に応じた行列の再計算の順に進みます。入力は Component、Actor 固有処理の順に渡ります。

`ActorManager::Create<T>()` が返すポインタは非所有です。フレームをまたぐ参照には [ActorHandle](../../toykit/actor-lifecycle.md) が使えます。`CreateComponent<T>()` や検索 API が返すポインタは Actor が所有する Component を指します。それぞれ破棄後は無効になります。

[Actor.h](../../../ToyLib/include/Engine/Core/Actor.h) · [ActorManager.h](../../../ToyLib/include/Engine/Core/ActorManager.h)

## Component

| API | 挙動 |
|---|---|
| `Component(Actor* owner, int order = 100)` | 所有 Actor と更新順を指定します。値が小さい Component から先に更新され、同じ値では登録順になります。 |
| `OnUpdate(float deltaTime)` | フレームごとに行う処理を実装します。 |
| `OnInput(const InputState& state)` | Component 固有の入力処理を実装します。 |
| `SetTickEnabled(bool)` / `IsTickEnabled()` | 入力と更新の配信を制御します。行列の通知、描画、衝突は独立しています。 |
| `OnTransformChanged()` | 所有 Actor のワールド行列が再計算された直後に呼ばれます。 |
| `GetOwner()` / `GetPosition()` / `GetUpdateOrder()` | 所有 Actor、位置、更新順を取得します。`GetPosition()` の既定実装は所有 Actor の位置を返します。 |

[Component.h](../../../ToyLib/include/Engine/Core/Component.h)

## 使用例

単一アプリの実行ファイルを作る例です。登録マクロで `ExampleApp` を指定し、`InitGame()` で毎フレーム X 軸方向へ移動する Actor を作ります。

```cpp
#include "ToyLib.h"

class DriftComponent final : public toy::Component
{
public:
    DriftComponent(toy::Actor* owner, float speed)
        : toy::Component(owner), mSpeed(speed)
    {
    }

    void OnUpdate(float deltaTime) override
    {
        toy::Actor* owner = GetOwner();
        Vector3 position = owner->GetPosition();
        position.x += mSpeed * deltaTime;
        owner->SetPosition(position);
    }

private:
    float mSpeed;
};

class ExampleApp final : public toy::Application
{
protected:
    void InitGame() override
    {
        auto* actor = GetActorManager()->Create<toy::Actor>();
        actor->CreateComponent<DriftComponent>(2.0f);
    }
};

TOYLIB_REGISTER_APP(ExampleApp)
```
