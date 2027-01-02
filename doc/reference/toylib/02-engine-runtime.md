# 第2章 Engine Runtime

[機能目次](README.md) · [宣言索引](headers.md) · [RAW 教材](../../toylib/README.md)

入力のフレーム状態、アニメーションの再生状態、ゲーム内時刻、単一起動を扱います。

ヘッダーは役割ごとに分かれています。入力とショートカットは `Input/`、再生処理とフラグは `Animation/`、ゲーム内時刻は `Environment/`、単一起動は `Engine/Runtime/` です。アニメーションのデータ定義と読み込みは `Asset/Animation/` にあります。

## 入力

ゲームはフェイスボタンを位置で指定します。配列の選択と表示名の変換は `InputSystem` が担当します。自動では接続した機器に従い、固定配列では接続した機器に関係なく選択した配列で表示します。決定（既定は East）とキャンセル（既定は South）は表記と独立して設定できます。割り当てを変更すると、割り当て先の表示名が返ります。

| 論理ボタン | 既定位置 | Nintendo | Xbox | Sony（PlayStation） | 既定キー |
|---|---|---|---|---|---|
| `North` | 上 | X | Y | △ | V |
| `South` | 下 | B | A | × | Z |
| `East` | 右 | A | B | ○ | X |
| `West` | 左 | Y | X | □ | C |


ゲームとランチャーは、Developer Mode の設定にかかわらず **右Ctrl+右Shift+Q** で終了します。macOS では **⌘+Q** も使えます。

**Esc** はゲーム側で自由に使えます。キャンセルを許可した選択肢や確認ダイアログでは、既定でキャンセルに割り当てられています。独自の UI では `state.Keyboard.Pressed(toy::Key::Escape)` で押した瞬間を判定できます。

| API | 挙動 |
|---|---|
| `InputSystem::State()` | そのフレームの `InputState` を参照で取得します。 |
| `InputState::Down(button)` | 論理ボタンが現在押されているかを調べます。 |
| `Pressed(button)` / `Released(button)` | そのフレームで押されたか、離されたかを調べます。 |
| `InputState::Keyboard` / `Mouse` / `Gamepad` | デバイス固有の入力状態を参照します。 |
| `state.Pressed(toy::InputAction::Confirm)` | 決定を判定します。`Cancel` は取り消しです。`Down`、`Released`、`State` にも渡せます。 |
| `InputSystem::GamepadLabel(toy::Button::East)` | キーボード使用中でもパッド表記を返します。決定・取り消しには `InputAction` を渡せます。 |
| `InputSystem::ButtonLabel(toy::InputAction::Confirm)` | 最後に使った機器の先頭の割り当てを返します。パッドの印字が不明な場合は位置を矢印で示します。 |
| `InputSystem::LoadButtonConfig(defaultPath, userPath)` | 論理ボタンと物理入力の割り当てを設定ファイルから読み込みます。 |

操作の割り当てを設定で差し替えたいときは `Button` を使います。単発の操作には `Pressed()`、押し続ける操作には `Down()` を使います。

設定ツールでは `Input/InputPreview.h` の `toy::InputPreview` を使えます。SDL の初期化後に生成し、`Configure(config)` に InputConfig と同じ構造の JSON を渡します。SDL イベントを `ProcessEvent(event)` に渡し、フレームごとに `Sample()` でゲームと同じ判定の入力を取得します。設定ファイルへの書き込みは行いません。`PressedKey` と `PressedButton` はイベントを物理コードに変換し、対象外なら各列挙型の `Count` を返します。`ParseButton` は設定にあるゲームパッド名を解釈します。SDL 終了前にプレビューを破棄してください。

ゲームは `ProcessInput(const toy::InputState& input)` に届く値を使います。コピーは次のフレームに進んでも変わりません。同じ操作に複数のキーを割り当てると、最初の押下と最後の解放だけを通知します。

| 論理入力 | 既定のキー（上・左・下・右） | 用途 |
|---|---|---|
| `LeftStick()` | ↑ ← ↓ → | 移動 |
| `RightStick()` | W A S D | カメラ |
| `DPadUp`、`DPadLeft`、`DPadDown`、`DPadRight` | I J K L | 独立したコマンド |

両スティックは右が +X、上が +Y です。実機のデッドゾーン外ではそのスティックの両軸を優先し、傾きの強さを保ちます。中立時はキー入力を使い、逆方向は相殺し、斜めは長さ 1 に正規化します。方向ボタンは各軸の該当方向の値が 0.5 以上で押下、0.35 未満で解放です。左スティックの押し込みは `L3`（既定は左 Ctrl）、右スティックの押し込みは `R3`（既定は右 Ctrl）です。

`InputConfig.json` の方向名は `LeftStick` または `RightStick` に `Up`、`Down`、`Left`、`Right` を付けます。既存のユーザー設定では、移動用の矢印キーを `LeftStickUp` などに、WASD を `RightStickUp` などに移し、十字キーには別のキーを指定してください。

```cpp
if (input.Keyboard.Pressed(toy::Key::Space)) Jump();
if (input.Mouse.Down(toy::MouseButton::Left)) Drag(input.Mouse.Delta());
Move(input.LeftStick());
if (input.Pressed(toy::Button::DPadUp)) UseItem();
```

各デバイスで `State(code)` は ButtonState の Idle、Pressed、Held、Released を返します。マウスの Position はウィンドウの論理座標、Delta と Wheel はフレーム内の累積値です。パッドは 1 台を自動選択し、切断後に再接続できます。

UIStack の処理後に `IApplicationUI::ProcessInput` が `true` を返すと、そのフレームは通常 Actor、`ProcessInput`、`ProcessCapturedInput` への配信を終了します。F9・F10 で画面を閉じた操作がゲームにも届くのを防ぎます。

それ以外でモーダル UI が入力を占有したフレームでは通常のゲームフックを呼ばず、必要なメニュー操作だけを `ProcessCapturedInput` で扱います。別窓の操作中は F3、F4、F9、F10 だけを配信します。`InputSystem::State()` は配信前の診断用で、別窓の操作中もパッドの状態を含みます。入力先は `Capture()` で確認できます。

[InputSystem.h](../../../ToyLib/include/Input/InputSystem.h)

## アニメーション再生

| API | 挙動 |
|---|---|
| `AnimationPlayer::Find(name)` | 完全一致した最初のクリップ ID を返します。空の名前や該当なしの場合は -1 です。モデル読み込み時に解決し、差し替え後は取得し直します。 |
| `Play(clip, flags)` | ループ再生します。同じループの再指定では再生位置を維持します。 |
| `PlayOnce(clip, next, flags)` | 単発再生します。next を省略するか -1 を渡すと最終姿勢を保持します。 |
| `PlayOnce(clip, OnceOptions, flags)` | 単発への入りと復帰を秒数で指定します。オプション内で next を省略すると元のループに戻ります。 |
| `CrossFade(clip, seconds, flags)` | 現在の姿勢から指定したループへ遷移します。遷移中に別のクリップを指定すると表示中の姿勢を引き継ぎます。 |
| `SetSpeed(rate)` / `Pause()` / `Resume()` | 有限の非負倍率を指定します。倍率はクリップ時間に適用し、遷移時間は実際の更新秒数で進みます。Pause は両方を止めます。 |
| `FixTranslation(node)` | 指定ノードの位置だけをクリップ先頭の値に固定します。空文字列で解除します。個体ごとの設定です。 |
| `CurrentClip()` / `GetNormalizedTime()` | 遷移中は遷移先の ID と正規化時間を返します。終端保持中の進捗は 1 です。 |
| `Pose()` / `Palette()` | ローカル姿勢と描画用行列を参照します。装備のワールド変換はコンポーネントの `BoneWorld(name, out)` から取得します。 |

`SkeletalMeshComponent::Animation()` はメッシュが未設定のとき nullptr を返します。
メッシュを差し替えるとプレイヤーも作り直されます。flags の既定値は `AnimFlags::None` です。

```cpp
if (auto* player = skin->Animation())
{
    const int run = player->Find("Run");
    if (run >= 0) player->CrossFade(run, .25f);
}
```

### 単発モーションのブレンド

```cpp
anim->PlayOnce(attack, {.blendIn = .1f, .blendOut = .2f});
```

入りの間も攻撃クリップの時間は進みます。攻撃の終了時点でループへ切り替え、単発の終端姿勢から復帰先の先頭へブレンドします。
復帰中は `IsPlayingOnce()` が false になり、単発の残像記録も終了します。両方の秒数は既定で 0 です。
復帰先を指定する場合は `.next = idle` を最後に加えます。`.next = -1` は終端保持で、blendOut は適用されません。
引数がクリップ ID だけの `PlayOnce(attack)` も従来どおり終端保持です。

ToyKit では `body.PlayAnimationOnce(attack, {.blendIn = .1f, .blendOut = .2f})` を使えます。
攻撃判定も制御する場合は `body.PlayAttack(attack, {.blendIn = .1f, .blendOut = .2f}, {.3f, .55f})` とします。

F4 の Animation タブで Actor とメッシュを選ぶと、時間、速度、ループ・停止状態、残像フラグ、遷移元と遷移先の重みを確認できます。
骨格図はモデル空間の正面（XY）と側面（ZY）です。黄色が最上位のボーン、水色が親子関係を表します。
`Skeleton Preview` は初期状態でオンです。骨格図の表示中は、選択中の個体の関節位置を最大毎秒30回再計算します。

[AnimationPlayer.h](../../../ToyLib/include/Animation/AnimationPlayer.h) · [SkeletalMeshComponent.h](../../../ToyLib/include/Graphics/Mesh/SkeletalMeshComponent.h)

## ゲーム内時刻と単一起動

| API | 挙動 |
|---|---|
| `TimeOfDaySystem::SetTime(hour, minute, second)` | ゲーム内時刻を設定します。 |
| `SetTimeScale(scale)` / `SetRunning(r)` | ゲーム内時刻の進行速度と進行の有無を設定します。 |
| `GetHourFloat()` / `GetTimeOfDay01()` | 時刻を時間単位または一日を1とする割合で取得します。 |
| `SingleInstance::IsLocked()` | 単一起動用のロックを取得できたかを返します。 |

通常のゲームループでは `Application` がゲーム内時刻を更新します。単一起動のロックは `SingleInstance` インスタンスの寿命に結び付いています。

[TimeOfDaySystem.h](../../../ToyLib/include/Environment/TimeOfDaySystem.h) · [SingleInstance.h](../../../ToyLib/include/Engine/Runtime/SingleInstance.h)

## 使用例

論理ボタン South を押したフレームだけ、ゲーム内時刻を朝6時に設定します。

```cpp
#include "ToyLib.h"

void HandleClockInput(toy::Application& app, const toy::InputState& input)
{
    if (input.Pressed(toy::Button::South))
    {
        app.GetTimeOfDaySystem()->SetTime(6);
    }
}
```
