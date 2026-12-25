# Player を作る二つの方法

目標は、移動とジャンプができ、敵をロックすると探索（Field）から戦闘（Battle）に移り、解除すると探索に戻る Player を作ること。A と B は独立した手順。両方を試せるように別のキャラクター ID を使う。

| 選び方 | A　Designer で組み立てる | B　C++ で定義して Designer で調整する |
|---|---|---|
| 作るキャラクター | GuideHero | CodeHero |
| Action | 登録済みの移動・ジャンプ・対象操作を使う | 移動・ジャンプを再利用し、ロック解除を自作する |
| Behavior | 標準の PlayerControl を選ぶ。必要なら Lua に変更 | Battle 用クラスを作る。必要なら Lua に変更 |
| 状態と遷移の変更場所 | Behavior Designer の Graph / Inspector | ゲームの C++ |
| 最初の保存結果 | Character JSON と専用の StateGraph JSON | Character JSON。原本はビルドしたゲームに含まれる |

**選ぶ基準は、誰が状態と遷移を変更するか。** A でもゲームが登録した C++ の Action や Behavior を使える。B でもステートごとに Lua を選べる。初めてなら A で動作を確認してから B のコードを読むと、各設定がどこに対応するか追いやすい。

## まず一つの操作を追う

| 担当 | ジャンプする場合 | ロックを解除する場合（B） |
|---|---|---|
| State Machine | 現在は Battle | 現在は Battle |
| Behavior | A ボタンの押下を見て Jump を要求 | B ボタンの押下を見て Release を要求 |
| Action | ジャンプを実行できるか判定して実行 | キャラクターのロックを解除 |
| 次の状態判定 | ロックが続いていれば Battle のまま | 解除条件を満たしたら Field へ移る |

ジャンプや剣を振るたびに State を増やす必要はない。入力やセンサーを見て「どの動作を要求するか」を Behavior に、「実行できるか、どう動くか」を Action に書く。Agent の観測やイベントを使って状態を切り替える規則はグラフに置く。NPC や Enemy なら入力の代わりに距離や索敵結果を判断材料にする。

## 共通の準備

1. 対象ゲームの `KitGear/Models/` にアニメーション付きモデルを用意する。既存の Player と同じモデルでもよい。B は先に下記のモジュールを登録してビルドする。
2. ランチャーの **ToyKit Gear → Asset Designer → キャラクター** でゲームを選び、**New** からモデルを開く。**ID** は A なら `GuideHero`、B なら `CodeHero`。半角英字で始め、半角英数字とアンダースコアを使う。**Name** は自由な表示名、**Role** は **Player** にする。
3. **Animation** で待機・移動・ジャンプなどにモデルのクリップを割り当てる。ここで選ぶのは見た目の動き。どのボタンでジャンプするかは Behavior が決める。
4. **Attributes → State Machine** を開く。ここから先は選んだ方法に沿って保存する。

## A　Designer で標準の Action と Behavior を組み合わせる

### 1　専用のグラフを作る

1. **State Machine → New from preset** を選び、**State Machine Preset** を **Player** にする。既存の C++ 原本を選ぶと構造が固定されるので、ここでは新規作成を使う。
2. 親画面の **Save** で ID を確認し、保存する。`KitGear/Characters/GuideHero.json` の `stateGraph` が `KitGear/StateGraphs/` 内の専用グラフを指す。以降はこのグラフを編集する。
3. **Open Behavior Designer → Graph** で初期状態の星が Field にあり、Field と Battle の間を行き来できることを確認する。Dialogue は会話中の割り込み、Dead は死亡時の移動先。

### 2　状態ごとに Behavior を確認する

1. **Inspector → States → Field** を選ぶ。右の **Behavior → Preset** で `ToyKit.PlayerControl` を確認する。変更するときは種類のボタンを押した後に候補も選ぶ。Battle も同じ設定で始める。
2. **State parameters** はその状態で使う値を調整する欄。実装が読む項目だけが動作に影響する。今回は既定値のままでよい。
3. **Transitions** で Field の `ToyKit.TargetLocked` が Battle への Change、Battle の `ToyKit.TargetReleased` が Field への Change になっていることを確認する。攻撃中は終了まで切り替えを待つ。
4. **Play** で下書きを試し、**Stop** で戻る。変更したら **Save** を押して子ウィンドウを閉じる。

### 3　どの Action が装備されたか確認する

親画面の **Actions** で下の五つと使用元の状態を確認する。[標準の PlayerControl](../../ToyKit/src/KitCharacter/CharacterRegistry.cpp) がすべて要求する。

| 入力 | 要求する Action | 渡すもの |
|---|---|---|
| 移動 | ToyKit.Move | 入力情報 |
| A を押した瞬間 | ToyKit.Jump | なし |
| L1 / R1 | ToyKit.SelectTarget | 入力情報 |
| L2 | ToyKit.LockTarget | なし |
| B | ToyKit.ReleaseTarget | なし |

生成時に全状態の Behavior の依存を集め、同じ Action は一度だけ装備する。Character JSON に actions を書く作業はない。**Try** は単体確認用。入力や標的を必要とする一連の操作は本編で試す。

### 4　任意で Battle だけ Lua にする

たとえば「戦闘中はジャンプを禁止する」なら、Field を残し、Battle だけ次の Behavior に替える。対象操作を残しておくと戦闘から戻れる。

1. ゲームの `KitGear/Scripts/Behaviors/` に次の同名の二つのファイルを置く。既存の ID と重複させない。
2. Designer でゲームを開き直し、**Battle → Behavior → Lua** で `GuideHero.Battle` を選ぶ。**Code → API Reference** で呼び出す Action を確認する。
3. **Play → Stop → Save** の後、本編で Field と Battle の両方を試す。Jump は Field が使い続けるので親の一覧には残る。使用元の違いを確認する。

`GuideHero_Battle.json`

```json
{
  "version": 1,
  "id": "GuideHero.Battle",
  "requiredActions": ["ToyKit.Move", "ToyKit.SelectTarget", "ToyKit.LockTarget", "ToyKit.ReleaseTarget"],
  "defaults": {}
}
```

`GuideHero_Battle.lua`

```lua
local Battle = {}

function Battle:onInput(ctx, input)
    ctx:request("ToyKit.Move", input)
    if input:pressed("B") then
        ctx:request("ToyKit.ReleaseTarget")
    elseif input:pressed("L2") then
        ctx:request("ToyKit.LockTarget")
    elseif input:pressed("L1") or input:pressed("R1") then
        ctx:request("ToyKit.SelectTarget", input)
    end
end

return Battle
```

ファイルを手で新規作成するときは初回の requiredActions も書く。省略すると同じ ID の登録済み定義を継承する扱いになる。Designer で独立した Lua を編集すると、文字列リテラルで書いた要求から必要な Action を抽出する。ID を文字列連結で作らない。入力を必要とする Action にはそのコールバックの input を渡す。元に戻すには Battle で再び **Preset → ToyKit.PlayerControl** を選んで保存する。

## B　Action から C++ で作り、キャラクターに割り当てる

以下の 1〜3 を順に一つの `CodeHero.h` に記述する。例ではゲームの名前空間を `sample` とする。Kit の [CharacterModule](../../ToyKit/include/KitCharacter/CharacterModule.h) と [PlayerStateMachine](../../ToyKit/include/KitCharacter/StateMachinePresets.h) を使う。

### 1　ロック解除を行う Action を作る

通常は `ToyKit.ReleaseTarget` を使える。この例では独自 Action の登録を学ぶため、InstantAction を使う。解除する操作をここに閉じ込めると、C++ と Lua のどちらからも同じ ID で呼べる。

```cpp
#pragma once
#include "KitCharacter/CharacterRuntime.h"
#include "KitCharacter/StateMachinePresets.h"

namespace sample {

class ReleaseAction final : public toy::kit::InstantAction
{
    std::string Id() const override { return "Sample.Release"; }
    std::string Description() const override { return "ロック解除"; }
    bool PlayerOnly() const override { return true; }

    bool Execute(toy::kit::Character& body,
                 const toy::kit::runtime::ActionRequest&) override
    {
        body.ReleaseTarget();
        return true;
    }
};
```

複数フレーム続く動作なら `toy::kit::Action` の Start、Update、Finish を使う。MP や発射済みの火球を状態遷移後も保持したい場合は [MomotaroState と FireAction](../../Game/OniTaiji/src/Momotaro.cpp) が参考になる。登録時にも定義を読み取るため、コンストラクタでシーンや実行中の個体を参照しない。

### 2　Battle の Behavior から要求する

RequiredActions にこの Behavior が使う ID を列挙する。B ボタンは解除専用とし、同じ入力で対象の切り替えを要求しない。Field は Kit 標準の入力処理を再利用する。

```cpp
class CodeBattle final : public toy::kit::Behavior
{
    std::string Id() const override { return "Sample.Battle"; }

    std::vector<std::string> RequiredActions() const override
    {
        return {"ToyKit.Move", "ToyKit.Jump", "Sample.Release"};
    }

    void Input(toy::kit::runtime::BehaviorContext& ctx,
               const toy::InputState& input) override
    {
        ctx.Request("ToyKit.Move", &input);
        if (input.Pressed(toy::Button::A))
            ctx.Request("ToyKit.Jump");
        if (input.Pressed(toy::Button::B))
            ctx.Request("Sample.Release");
    }
};
```

ほかの状態が装備した Action でも、この Behavior の宣言に含まれなければ要求できない。ボタンを変えるときは Input、解除時の効果を変えるときは Execute を編集する。

### 3　Battle にセットして登録する

```cpp
class HeroMachine final : public toy::kit::PlayerStateMachine
{
    void Configure() override
    {
        State("Battle").Behavior<CodeBattle>();
    }
};

class CodeHero final : public toy::kit::CharacterModule
{
    void RegisterActions() override { Action<ReleaseAction>(); }
    void RegisterBehaviors() override { Behavior<CodeBattle>(); }
    void RegisterStates() override
    {
        StateMachine<HeroMachine>("HeroGraph").AssignTo("CodeHero");
    }
};

} // namespace sample
```

- Configure は標準構成の生成後に呼ばれる。Battle の実装を替えても Field、会話からの復帰、死亡時のリセット、遷移条件は残る。独自条件を使うときは RegisterConditions で条件 ID と判定関数を登録する。
- `HeroGraph` は原本の ID、`CodeHero` は Character Designer の ID。AssignTo に表示名やモデル名を渡さない。
- 継承したクラスをモジュールの登録関数に列挙し、次の手順でゲームにモジュールを登録する。標準 Action の再登録は不要。

### 4　ゲームと Designer に認識させる

1. [GameApp.cpp の例](../../Game/OniTaiji/src/GameApp.cpp) と同様にゲームのソースで `#include "CodeHero.h"` を追加し、GameApp のコンストラクタ内で `Register<sample::CodeHero>();` を一度呼ぶ。
2. 対象ゲームを含めて再ビルドし、Studio を起動し直す。ゲームをリンクした Studio は同じ登録内容を使う。未リンクで編集する場合は下記の API 一覧も更新する。
3. 共通の準備に従い **New** から `CodeHero` を作る。**Attributes → State Machine** に **HeroGraph [C++]** と **割り当て固定** が表示されることを確認して **Save**。Character JSON の `stateGraph` は省略される。専用のグラフ JSON は作らない。
4. **Actions** で `Sample.Release` の使用元が Battle であることを確認する。**Open Behavior Designer → Inspector** で Field は PlayerControl、Battle は C++ の Sample.Battle になっていることを確認する。
5. **Graph** でノードを選んで遷移を確認する。状態の追加や遷移の編集は C++ 側で行う。無効な操作にカーソルを合わせると理由が表示される。

### 5　実例の Momotaro で Battle だけを Lua に切り替える

OniTaiji を開き、既存の Momotaro で試す。Momotaro はグラフ ID とキャラクター ID がどちらも `Momotaro`。登録済みのコードを追加登録する必要はない。既存の差分がある場合は先に控えておく。

| 順序 | 実装を追う場所 | 確認する内容 |
|---|---|---|
| 1 | [Momotaro.cpp](../../Game/OniTaiji/src/Momotaro.cpp) の RegisterActions | Fire、Heal を登録し、標準の Melee に剣の設定と演出を適用 |
| 2 | [MomotaroBehavior.h](../../Game/OniTaiji/src/MomotaroBehavior.h) と [MomotaroBehavior.cpp](../../Game/OniTaiji/src/MomotaroBehavior.cpp) | 標準の Move、Jump、SelectTarget、ReleaseTarget、Melee を加えた七つを宣言。入力に応じて要求 |
| 3 | Momotaro.cpp の RegisterBehaviors、RegisterConditions、RegisterStates | Field と Battle を登録し、ロック条件と原本を結び付けて Momotaro に割り当てる |
| 4 | [Lua の宣言](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Momotaro_Battle.json) と [Lua 本体](../../Game/OniTaiji/KitGear/Scripts/Behaviors/Momotaro_Battle.lua) | 同じ Behavior ID の C++ 版から必要な Action の宣言を引き継ぐ |

1. **Momotaro → Open Behavior Designer → Battle → Lua** で `OniTaiji.Momotaro.Battle` を選ぶ。Field は C++ のままにする。
2. **Code** で B 単独の解除と L2＋B の剣攻撃を比較する。C++ の `ctx.Request("ToyKit.ReleaseTarget")` と Lua の `ctx:request("ToyKit.ReleaseTarget")` は同じ Action に届く。
3. **Save overrides** を押す。初期構成からこの変更だけを行うと、`KitGear/BehaviorOverrides/Momotaro.json` に Battle の実装種別だけが差分として残る。Lua 本文を編集した場合はスクリプトも保存対象になる。
4. 開き直し、Field が C++、Battle が Lua であることを確認する。本編でロックし、L2＋B で剣攻撃、攻撃終了後に B 単独で解除して Field に戻ることを確かめる。
5. Battle だけを戻すなら同じ ID の C++ 版を選び直して保存する。**More → Reset overrides → Save overrides** はそのキャラクターの全状態の差分を消す。Lua の本文を以前の版に戻す操作は含まれない。

## 本編での確認と切り分け

1. [シーンへの組み込みと配置](character-workflow.md) に従い、レイアウトの `player.type` に作成した ID を指定する。ロック可能な敵を近くに配置する。キャラクターを保存しただけでは既存のシーンの Player は入れ替わらない。
2. シーンを作り直すかゲームを再起動する。探索中に移動と A のジャンプを試し、L1 または R1 で敵をロックする。Battle で選んだ実装の操作を試し、解除後に Field の操作に戻ることを確認する。
3. **Play** は下書き、**Test Character** は保存済みの行動定義を使う。手動遷移は状態ごとの動作確認に使い、実際のロック条件や技の判定は本編でも確認する。

| 困ったとき | 確認する順番 |
|---|---|
| State Machine が変更できない | AssignTo の固定表示を確認する。固定されていない場合は子画面で保存または Reload し、閉じる |
| C++ のグラフを選べるのに構造を編集できない | AssignTo がない場合も C++ 原本の構造は固定。割り当てを変更できることと構造の編集可否は別 |
| Action が出ない | ゲームへのモジュール登録、RegisterActions、Behavior の依存宣言、ステートへの割り当て、保存の順に追う |
| Action が拒否される | 現在の状態の依存宣言、Role、入力引数、標的、実行中の技、MP、待ち時間を確認する。履歴は Recent actions で見る |
| C++ の変更が反映されない | ビルドしたゲーム、キャラクター ID、保存済みの差分を確認する。同名の StateGraphs JSON は C++ 原本を置き換えない |
| 別名で作ったキャラクターに調整がない | C++ 原本を使う Save As では元 ID の差分は引き継がない。新 ID で調整して保存する |

### 未リンクの Designer に登録内容を渡す

対象ゲームを ActiveGames.txt に含めて CMake を構成する。以下は単一構成でビルド先が `build/game`、対象が OniTaiji の例。別ゲームではゲーム名と出力先を両方変更する。

```sh
cmake --build build/game --target GenerateCharacterAPI
build/game/CharacterAPI OniTaiji Game/OniTaiji/KitGear/Generated --write
build/game/CharacterAPI OniTaiji Game/OniTaiji/KitGear/Generated --check
```

最初のコマンドはビルド先の一覧を生成する。次の二つでゲーム側の `CharacterAPI.json` を更新、照合する。一覧を渡すと定義と割り当てを参照できる。ゲーム固有の C++ の実行にはリンク済みの Studio または本編を使う。本編は生成一覧に依存しない。

[Character Designer 操作ガイド](designers/character.md) · [Momotaro の技と入力](../examples/onitaiji-player.md) · [新しいゲームの最初のシーン](character-workflow.md)
