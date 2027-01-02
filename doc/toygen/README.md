# ToyGen でゲームやシミュレーションを生成する

[ドキュメント総合目次](../README.md)

ToyLib を基盤に、AI コーディングでゲームやシミュレーションを組み立てる C++20 ライブラリです。公開 API の入口は `ToyGen/ToyGen.h` です。

## 何をどこまで任せるか

最初の目標は、外部ファイルなしで水色の球体を表示し、視点を操作できることです。[ランチャー](../setup/launcher.md) から既存作品を起動できる状態で進めます。

| 自分で決める | AI に渡す条件 | 確認する結果 |
|---|---|---|
| 作品 ID | Sandbox に新規作成、同名の作品は上書きしない | ID と Entry.h の名前空間が一致 |
| 遊び方 | 入力と成功・失敗の条件を別々に書く | 片方だけ押し続けても連続成功しない |
| 対応環境 | GL と VK 両方か VK 専用かを指定 | GL 対応時は計算シェーダーがなくても起動 |

## AI に生成を依頼する

[環境構築](../setup/README.md) を済ませ、リポジトリのルートでコーディングエージェントに作りたいもの、操作方法、動作確認の条件を伝えます。

> ToyGen を使って、原点に水色の球体を表示する Sphere Demo を作ってください。Sandbox/SphereDemo/Entry.h に起動クラスと登録情報をまとめてください。外部素材は使わず、球体の上に「Sphere」と表示し、左ドラッグでカメラを回転、ホイールでズームできるようにしてください。Game/ActiveGames.txt の既存の選択を残して SphereDemo を追加し、PrepareRun をビルドして、起動 ID SphereDemo で確認できたことを報告してください。

## 入力を使う作品

生成するコードでは [InputState](../reference/toylib/02-engine-runtime.md#入力) と ToyLib の列挙型を使います。例として `Pressed(input, toy::Key::Space)`、`input.Mouse.Down(toy::MouseButton::Left)`、`input.Pressed(toy::Button::South)` が使えます。

## 音声を使う作品

生成する C++ では [AudioSystem](../reference/toylib/10-audio.md) を使い、マウント定数と相対パスを分けます。Application の派生クラスなら `GetAudioSystem()->PlaySE(toy::Mount::ToyKit, "SE/Hit.wav")` で共通の効果音を鳴らせます。作品の Assets に置いた曲は `GetAudioSystem()->PlayMusic(toy::MusicLayer::Scene, toy::Mount::Assets, "BGM/Field.ogg")` で再生します。必要に応じて `Audio/AudioSystem.h` をインクルードしてください。

## 最小例

生成結果と見比べるための例です。このまま `Sandbox/SphereDemo/Entry.h` に保存し、「ゲーム」一覧で選択して試せます。共有するときは作品フォルダを `Game/` へ移動します。シーン初期化は `InitGame`、入力は `ProcessInput`、毎フレームの更新は `UpdateGame` に書きます。

```cpp
#pragma once

#include "ToyGen/ToyGen.h"

class SphereDemo final : public toygen::App
{
protected:
    const char* GetGameWindowTitle() const override { return "Sphere Demo"; }

    void InitGame() override
    {
        const Vector3 cyan{0.30f, 0.72f, 0.92f};
        SetSceneStyle({});
        AddSphere(Vector3::Zero, 1.0f, {.color = cyan});
        AddPointLight(Vector3{3.0f, 4.0f, 5.0f});
        AddLabel(Vector3{0.0f, 1.4f, 0.0f}, "Sphere", cyan);
        mCamera = AddOrbitCamera();
    }

    void ProcessInput(const toy::InputState& input) override
    {
        mCamera->Navigate(input);
    }

    void UpdateGame(float) override
    {
        mCamera->Aim(Vector3::Zero);
    }

private:
    std::optional<toygen::OrbitCamera> mCamera;
};

namespace game_entry::SphereDemo
{
using Application = ::SphereDemo;
inline constexpr char DisplayName[] = "Sphere Demo";
}
```

## 生成した作品を確認する

ランチャーの「ゲーム」一覧で SphereDemo が選択済みか確認し、終了します。[OS 別の手順](../setup/launcher.md) で `PrepareRun` を再ビルドし、実行ファイルのあるディレクトリで次のコマンドを実行します。

| OS | コマンド |
|---|---|
| Windows（PowerShell） | `.\GameApp.exe --game SphereDemo` |
| macOS・Linux | `./GameApp --game SphereDemo` |

水色の球体とラベルが見えたら、左ドラッグとホイールで視点を動かします。作品が一覧に出ない場合は、[登録方法](../setup/launcher.md#起動するゲーム) に沿ってフォルダ名と名前空間の末尾が一致しているか確認します。

## デモにルールを加えてゲームにする

次は、中心の球体を回る衛星が目印に重なった瞬間を狙うゲームにします。変更を一つずつ依頼すると、動きと判定を別々に確かめられます。

| 段階 | 追加で依頼する内容 | 遊んで確かめること |
|---|---|---|
| 動き | 中心から半径 3 の XZ 平面上を小さな衛星が 4 秒で一周するようにして。経過時間から座標を計算し、軌道上の +X 側に目印を置いて。 | 目印を通過する間隔は約 4 秒か |
| 操作 | Space を押した瞬間、衛星の中心と目印の距離が 0.5 以下なら成功にして。結果を表示して衛星を止めて。 | 目印のそばでは成功し、反対側では失敗するか |
| 再挑戦 | 結果表示中に R を押したら、衛星を目印の反対側に戻して再開して。左ドラッグとズームは残して。 | 再挑戦のたびに同じ位置から始まり、前の結果が消えるか |

判定が見た目とずれるときは、カメラを回して確認します。画面上で重なっていても奥行きが違う場合があります。真上から見下ろす固定カメラにすると、距離を判断しやすくなります。

天体を複数扱う作品も試すなら [Solar System の操作と外観設定](../examples/solar-system.md) を参照してください。

## 参考情報

[公開 API](../reference/toygen/README.md)、[構成](../development/architecture/toygen.md)、[設計判断](../development/design/toygen.md) を参照してください。
