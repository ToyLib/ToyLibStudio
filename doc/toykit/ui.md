# UI 利用ガイド（ToyLib / ToyKit）

ゲーム作者向けに、ToyLib の UI 部品（メッセージ / 選択肢 / 確認ダイアログ）の使い方と、
UI を開いている間の入力のルールをまとめる。画像アセットは不要で、ウィンドウの背景・枠線・カーソルは
すべてコードで生成したテクスチャで描かれる。

実体:
- UI 部品: [MessageBoxActor.h](../../ToyLib/include/UI/MessageBoxActor.h) /
  [ChoiceListActor.h](../../ToyLib/include/UI/ChoiceListActor.h) /
  [ConfirmDialogActor.h](../../ToyLib/include/UI/ConfirmDialogActor.h)
- 土台: [UIScreen.h](../../ToyLib/include/UI/UIScreen.h)（UI の基底 Actor）/
  [UIStack.h](../../ToyLib/include/UI/UIStack.h)（入力の配送）/
  [UILayout.h](../../ToyLib/include/UI/UILayout.h)（配置）/
  [UIFrame.h](../../ToyLib/include/UI/UIFrame.h)（背景・枠線）
- 使用例: [TitleMenu.json](../../Game/OniTaiji/KitGear/Menus/TitleMenu.json)（選択肢）/
  [MasterTalk.json](../../Game/OniTaiji/KitGear/Scenarios/MasterTalk.json)（選択肢付きメッセージ）/
  [FieldMenu.cpp](../../Game/OniTaiji/src/Field/FieldMenu.cpp)（再訪時のポーズメニュー）/
  [GameApp.cpp](../../Game/OniTaiji/src/GameApp.cpp)（ポーズメニューの有効化）
- ポーズメニュー: [PauseMenu.h](../../ToyKit/include/KitUI/Menu/PauseMenu.h) /
  [GameFlow.h](../../ToyKit/include/KitCore/Flow/GameFlow.h)（ToyKit の標準機能）

---

## ToyKit の HUD 部品

### KitGear の定義から生成する

F10 → HUD で Panel、Text、Gauge の枠を選び、**Create widget** をオンにする。
操作説明などは Text の **Fixed text** にチェックを入れて入力する。スコアなどゲームが更新する文はオフにしておく。
色やフォントを調整したら **Save** で保存する。

### プレイヤーの値をゲージに接続する

F10 → HUD で Gauge を選び、**部品を生成 → データソース** を設定する。[草原](../../Game/OniTaiji/KitGear/HUDs/Field.json) と [雪原](../../Game/OniTaiji/KitGear/HUDs/Snow.json) では次の組み合わせを使っている。

| ゲージ | データソース | 表示 |
|---|---|---|
| PlayerHP | プレイヤーのHP | 現在HPと最大HP |
| PlayerMP | プレイヤーのリソース残量 / MP | 現在MPと最大MP |
| MagicCooldown | プレイヤーの再使用までの進捗 / MP | 火球と回復に共通する待ち時間の進捗。再使用可能になると満タン |

リソースの候補は Character Designer で保存した全プレイヤーの定義から取得する。実行時は現在のプレイヤーだけを参照する。プレイヤーや値がない間はそのゲージを隠す。スロット名を変更しても接続は維持される。

### 操作案内と会話枠

HUD Designer の **標準HUDを追加** で **操作案内（InteractionHint）** と **会話枠（DialogueBox）** を選んで保存する。ToyKit が自動で接続する。[予約 ID と表示条件](../reference/toykit/08-kit-hud.md#標準hudと予約id) を参照。

### キャラクターの名札と HP

標準の名札は Scene が登録する。ボスや同行者の固定 HP は `GetActorHud().BindHealth`、プレイヤーは HUD の `PlayerHP` ソースを使う。[ActorHud の利用例と解除方法](ActorHUD.md) を参照。

### C++ から値を渡す

**手動（C++）** を選んだ場合、`DefineUI` で表示する値とスロット ID を結び付ける。初回表示、レイアウトの再読み込み、各 Tick の最後に ToyKit が値を取得する。

```cpp
void DefineUI() override
{
    Hud().BindText("Score", [this] { return "星 " + std::to_string(collected); });
    Hud().BindGauge("Pulse", [this] { return pulseCooldown.Progress(); });
}
```

`BindGauge` に返す値は 0〜1 の割合。数値や色も更新するときは部品と KitGear の設定色を受け取る。同じスロットに C++ の `BindGauge` と Gear のデータソースを指定した場合は C++ を優先する。

```cpp
Hud().BindGauge("PlayerHP", [this](toy::kit::HudGauge& gauge, const Vector3& normal) {
    const auto status = mPlayer->GetStatus();
    if (!status) return;
    gauge.SetValue(status->hp, status->maxHp);
    gauge.SetColor(gauge.Ratio() <= .3f ? Vector3(.95f, .25f, .2f) : normal);
});
```

`BindGauge` の戻り値を保存し、`Hud().UnbindGauge(id, registration)` でその登録だけを解除できる。別の登録に置き換わっていたら false を返す。`ShowGaugeWhen` の条件は独立して再登録後も有効で、解除には `ShowGaugeWhen(id, {})` を使う。

コールバックはシーン終了時に解除される。シーンの寿命より短い変数を参照でキャプチャしない。同じ ID を再登録すると最後の設定を使う。ポーズ直前に表示を確定するときは `Hud().UpdateValues()` を呼ぶ。

`Hud().Text(id)`、`Hud().Panel(id)`、`Hud().Gauge(id)` は指定した型と ID の自動生成部品がなければ `nullptr` を返す。
編集で枠の削除や型変更ができるため、更新時に取得し直す。
### C++ で HUD の配置を定義する

[Star Relay の MakeRunHud](../../Game/StarRelay/Scenes/RunScene.cpp) は親子の枠を組み立てて `HudLayoutDesc` を返す。`DefineUI()` で `SetHudLayout(MakeRunHud(Defaults().hud))` を呼び、枠の ID に値を結び付ける。初回表示と `ReloadDefinitions(SceneReloadScope::Hud)` はこの定義を使う。HUD の割り当てファイルとレイアウトファイルは読み込まない。Gear の HUD 編集は無効になり、Check で実行中の定義を検査できる。

### C++ で部品を生成する

[HudWidgets.h](../../ToyKit/include/KitUI/HUD/HudWidgets.h) の部品は、シーンの初期化時に Actor に追加する。
HUD エディタのスロット ID と型が一致するとその配置を使い、未配置や型違いの場合はコードの既定位置に戻る。

```cpp
// IScene::DefineUI() 内。mHp は toy::kit::HudGauge* のメンバー。
using namespace toy::kit;
auto* owner = CreateActor<toy::Actor>();
auto font = GetApp()->GetAssetManager()->GetFont(toy::Mount::ToyKit, "Font/rounded-mplus-1c-bold.ttf", 18);
CreateHudPanel(*owner, Hud(), "Status", {Vector2(10, 10), Vector2(340, 48)},
               Vector3(0.05f, 0.05f, 0.08f), 0.6f);
mHp = owner->CreateComponent<HudGauge>(Hud(), "HP", HudGaugeDesc{
    .fallback = {Vector2(22, 20), Vector2(316, 26)},
    .font = font, .label = "HP", .color = Vector3(0.25f, 0.85f, 0.35f)});
mHp->SetValue(75, 100);
auto* hint = toy::kit::CreateHudText(*owner, Hud(), "Hint",
    {Vector2(22, 64), Vector2(316, 26)}, font);
hint->SetText("話しかける");
```

- `SetValue(現在値, 最大値)` は数値とバーを更新する。最大値が 0 以下ならバーは空になる。
- `SetRatio(割合)` はバーだけを 0〜1 の範囲で更新する。待ち時間などの表示は `SetText()` で別に指定できる。
- 親パネルの表示条件は HUD データ上の子にも適用される。ゲージの値は非表示中も更新できる。
- 部品のポインターは所有 Actor の生存中だけ使用する。

### 再使用までの進捗を表示する

再使用待ちには [Cooldown](../../ToyKit/include/KitGameplay/Cooldown.h) を使う。使用時に `timer.Start(seconds)` を呼び、シーンの `Update(dt)` で `timer.Update(dt)` を一度だけ呼ぶ。GameFlow のポーズ中はこの更新が止まる。HUD の再読み込み時は表示だけを更新する。

```cpp
if (auto* gauge = Hud().Gauge("Pulse"))
{
    const float progress = timer.Progress();
    gauge->SetRatio(progress);
    gauge->SetText(std::to_string(static_cast<int>(100 * progress)) + "%");
}
```

`IsReady()` は再使用可能、`IsActive()` は計時中を表す。効果時間と再使用時間が異なる場合は、[Star Relay](../../Game/StarRelay/Scenes/RelayScene.h) のように別々のタイマーで管理する。

## 1. 部品一覧

| 部品 | 見た目 | 主な用途 |
|---|---|---|
| `MessageBoxActor` | 画面下の会話ウィンドウ。折り返し・改ページ・文字送り・▼ インジケータ付き | 会話、ストーリー、説明文 |
| `MessageBoxActor` + `ChoiceListActor` | メッセージを読み終えると右上に選択肢が出る | 会話の分岐 |
| `ChoiceListActor` | 縦並びの選択肢リスト | タイトルメニュー、コマンド選択 |
| `ConfirmDialogActor` | 画面中央の質問文 + 横並びの はい / いいえ | シーン移動・セーブ等の確認 |
| ポーズメニュー（`GameFlow`） | Start で開く「再開 / …」のメニュー。開いている間ゲームが止まる | どのシーンでも使う共通メニュー |

どの部品も同じ流儀で使う:

1. Scene の `DefineUI()` で `Desc` を組み立てて `CreateActor()` し、ポインタをメンバに持つ
2. 必要になったら `Show(..., コールバック)` で開く
3. プレイヤーが決定・閉じると、**UI が閉じてから** コールバックが呼ばれる

コールバックの中でシーン切り替え（`RequestChange`）や、別の UI を開く・同じ UI を開き直すことをしてよい。

---

## 2. 基本ルール（最重要）

### UI を開いている間、シーンの `ProcessInput()` は呼ばれない

モーダル UI が入力を占有したフレームでは、Application の通常の `ProcessInput(input)` に代わり `ProcessCapturedInput(input)` が呼ばれます。ポーズ解除など必要な処理だけをここに書きます。ゲーム進行用の入力を二重に配信しないでください。

通常の Actor と Component への入力は止まります。`SetAlwaysReceiveInput(true)` を設定した Actor は例外です。アプリの開発用 UI は別経路で入力を受け取ります。[配信順の実装](../../ToyLib/src/Engine/Core/Application.cpp)

### ゲームを止めるかどうかは `pauseGame` で選ぶ

既定では、UI が止めるのは「入力」だけで、Scene の `Update()` や Actor の更新は動き続ける
（モンスターは動き、時間も進む）。会話中も背景のキャラを動かしておきたい場合はこのままでよい。

UI を開いている間ゲームを止めたい場合は、各部品の `Desc.pauseGame = true` にする
（[FieldMenu.cpp](../../Game/OniTaiji/src/Field/FieldMenu.cpp) の確認ダイアログが例）。

```cpp
toy::ConfirmDialogActor::Desc confirmDesc;
confirmDesc.pauseGame = true;   // 確認中はキャラや時間を止める
```

開いている間、止まるもの / 動き続けるもの:

| 止まる | 動き続ける |
|---|---|
| Scene の `Update()`（`mPlayer->Update()` など Scene から呼ぶ更新も含む） | UI 部品（文字送り・開閉アニメーション・▼） |
| 通常の Actor と、その Component の更新（アニメーション・移動など） | `Actor::SetUpdateWhilePaused(true)` を付けた Actor、`DebugMonitor` の統計更新 |
| 時刻（`TimeOfDaySystem`）と物理（当たり判定） | `Application::UpdateGame()` フック、シーン切り替えのフェード、サウンド |

- UI が閉じた（決定した）瞬間に再開する。閉じるアニメーション中はもう動いている。
- 天候（雨・雪のオーバーレイ、空）とポストエフェクトのアニメーションは実時間で動いているので、
  停止中も動き続ける（12章）。

### Actor は Scene の `CreateActor()` で作る

UI 部品も Actor なので、[actor-lifecycle.md](actor-lifecycle.md) の通り
Scene の `CreateActor()` で作り、シーン終了前に消える可能性がある場合は [ActorHandle](actor-lifecycle.md) を保持する。シーン終了時には生存中の Actor に破棄を要求する。

---

## 3. メッセージ（`MessageBoxActor`）

```cpp
// DefineUI() など
auto font = GetApp()->GetAssetManager()->GetFont(toy::Mount::ToyKit, "Font/rounded-mplus-1c-bold.ttf", 20);

toy::MessageBoxActor::Desc d;
d.layout.anchor = toy::UIAnchor::Bottom;   // 画面下中央
d.layout.offset = Vector2(0, -20);         // 下端から 20px 上
d.layout.size   = Vector2(680, 180);
d.padding       = Vector2(18, 14);
d.font          = font;
mMsg = CreateActor<toy::MessageBoxActor>(d);

// 開く（閉じたときの処理は省略可）
mMsg->Show("こんにちは。\nここは ToyLib の村です。",
           [this]() { /* 閉じた後の処理 */ });
```

- 文章は枠の幅で自動的に折り返し、枠に入りきらない分は自動で改ページされる。`\n` で明示的に改行できる。
- 文字は1文字ずつ表示される（文字送り）。ページを出し切ると右下に ▼ が出て、上下に揺れる。
- **Confirm**：文字送り中なら全文表示 → 次のページ → 最後のページなら閉じる
- **Cancel**：その場で閉じる（`Desc.allowCancel = false` で無効化できる）
- `IsOpen()` で開いているかを調べられる。

### 演出に合わせた自動送り

`ShowAuto(text)` は通常会話と枠・フォント・本文の配置を共有し、先頭ページを一度に表示する。UI スタックに積まないため、決定操作やゲームの一時停止は発生しない。呼び出し側で演出の時刻に合わせて文を差し替え、終了時に `ShowAuto("")` で消去する。戻り値はページ数で、2 以上なら表示する文を分ける。通常会話の表示中と閉じる途中は変更せず、消去時と同じく 0 を返す。

標準 HUD を使うシーンでは `Dialogue()->SetCaption(text)` がこの処理を行う。`PreviewMessage()` は Designer のプレビュー専用とする。

主な `Desc` 項目:

| 項目 | 内容 | 既定 |
|---|---|---|
| `layout` | 配置（8章） | 画面下中央、下端から 40px 上、640x160 |
| `padding` | 枠の内側の余白 | (16, 16) |
| `frame` | 背景・枠線（9章） | 角丸 8px、背景アルファ 0.5 |
| `transition` | 開閉アニメーション | 0.15 秒で下から浮き上がる |
| `textColor` / `lineGapPx` | 文字色・行間 | 白 / 2px |
| `showIndicator` / `indicatorText` | ▼ を出すか / その文字 | true / `"▼"` |
| `pauseGame` | 開いている間ゲームを止めるか（2章） | false |
| `font` | フォント | 下の注意を参照 |

> `font` を省略すると `ToyKit/Font/rounded-mplus-1c-bold.ttf` を使用する。

---

## 4. 選択肢付きメッセージ（`ShowWithChoices`）

以下の遷移例では [GameApp](../../Game/OniTaiji/src/GameApp.cpp) でシーンを ID 登録しておく。

メッセージを読み終えたところで選択肢を出したい場合は、メッセージに選択肢リストを渡しておき、
`ShowWithChoices()` で開く。

```cpp
// DefineUI() など：選択肢リストを作ってメッセージに渡す
toy::ChoiceListActor::Desc choiceDesc;
choiceDesc.font        = font;
choiceDesc.layout.size = Vector2(220.0f, 0.0f);   // 幅だけ指定（高さは項目数から自動）
choiceDesc.allowCancel = false;                   // 必ずどれかを選ばせる
mMsg->AttachChoiceList(CreateActor<toy::ChoiceListActor>(choiceDesc));

// 開く
mMsg->ShowWithChoices(story, { "次へ進む", "もう一度読む" },
                      [this](int index)
                      {
                          if (index == 0) RequestChange("Field");
                          else            OpenMessage();   // もう一度最初から
                      });
```

- 最後のページを出し切ると、メッセージの **右上（右端をそろえた位置）** に選択肢が自動で出る。
  選択肢の位置は自分で指定しなくてよい（`layout.size` の幅だけが使われる）。
- 選んでいる間もメッセージは表示されたまま。入力は選択肢リストが受け取る。
- 決定すると、メッセージと選択肢が閉じてから `onDecide(index)` が呼ばれる。
- 選択肢付きのときは、メッセージの Cancel で閉じる機能は無効になる（選ばずに閉じられないように）。
- 選択肢リストで Cancel（キャンセル）した場合はメッセージに戻り、Confirm でもう一度選択肢を出せる。
  キャンセル自体を禁止するなら `allowCancel = false`。
- `AttachChoiceList()` をせずに `ShowWithChoices()` を呼ぶと、ログを出して普通のメッセージとして開く。

---

## 5. 選択肢リスト（`ChoiceListActor`）

[鬼退治のタイトル](../../Game/OniTaiji/KitGear/HUDs/Title.json) では、HUD デザイナで最上位の空のパネル「StartMenu」を選び、「入力でメニューを開く」を有効にしています。Confirm または Start で開き、「次へ進む」で `OniTaiji.Started` を送ります。[TitleMenu](../../Game/OniTaiji/KitGear/Menus/TitleMenu.json) の「やめる」は Close で閉じます。

鬼退治の第一幕では、ボス撃破後に師匠と話して次のステージへ進みます。「まだ行かない」が初期選択です。ポーズメニューの移動先は再訪時にだけ表示します。

時計の書式には時を表す `{HH}` と分を表す `{mm}` を使えます。雪原では分を `00` に固定しています。HP の警告色としきい値、魔法ゲージの待機色と待機中・準備完了の文言も各ウィジェットで編集できます。HP・MP・魔法の再使用時間は各ゲージのデータソースで指定します。

単独のメニューを C++ で組み立てる場合の例です。

```cpp
// DefineWorld() / DefineUI() など
toy::ChoiceListActor::Desc menuDesc;
menuDesc.font          = GetApp()->GetAssetManager()->GetFont(toy::Mount::ToyKit, "Font/rounded-mplus-1c-bold.ttf", 22);
menuDesc.layout.anchor = toy::UIAnchor::Bottom;
menuDesc.layout.offset = Vector2(0.0f, -80.0f);
menuDesc.layout.size   = Vector2(240.0f, 0.0f);   // 高さ 0 = 項目数から自動
mMenu = CreateActor<toy::ChoiceListActor>(menuDesc);

// ProcessInput() など
mMenu->Show({ "次へ進む", "やめる" },
            [this](int index) { if (index == 0) RequestChange("Prologue"); },
            nullptr,   // キャンセル時の処理（省略可）
            0);        // 最初に選んでおく項目（省略可）
```

- **上下**で選択、**Confirm** で決定、**Cancel** でキャンセル（`allowCancel = false` で無効）。
- `wrap = true`（既定）なら、端から反対側へ回り込む。
- 項目数は `Show()` のたびに変えてよい。

主な `Desc` 項目: `layout` / `padding` / `itemHeight`（1行の高さ、既定 36px）/ `frame` / `transition` /
`cursorColor`・`cursorAlpha`・`cursorRadius`（カーソル帯）/ `textColor`・`selectedTextColor` /
`font` / `allowCancel` / `wrap` / `pauseGame`。

---

## 6. 確認ダイアログ（`ConfirmDialogActor`）

「はい / いいえ」を聞くだけの画面中央のダイアログ（[FieldMenu.cpp](../../Game/OniTaiji/src/Field/FieldMenu.cpp)）。

```cpp
// DefineUI()
toy::ConfirmDialogActor::Desc confirmDesc;
confirmDesc.font      = GetApp()->GetAssetManager()->GetFont(toy::Mount::ToyKit, "Font/rounded-mplus-1c-bold.ttf", 22);
confirmDesc.pauseGame = true;
mConfirm = CreateActor<toy::ConfirmDialogActor>(confirmDesc);

// 開きたいところで（FieldScene ではポーズメニューの項目から開いている。7章）
mConfirm->Show("雪原へ移動しますか？",
               [this](bool yes)
               {
                   if (yes) RequestChange("Snow");
               });
```

- **左右**（上下・A / D キーでも可）で はい / いいえ を切り替え、**Confirm** で決定。
- **Cancel** は「いいえ」として扱う（`allowCancel = false` で無効）。
- `Show()` の第3引数 `defaultYes`（既定 true）を `false` にすると、「いいえ」を選んだ状態で開く。
  セーブデータの削除など、うっかり決定されると困る確認では `false` にする。
- 質問文は枠の幅で折り返す。長い文章を入れる場合は `layout.size` を大きくする（既定 400x160）。
- ボタンの文言は `yesText` / `noText` で変えられる。
- `pauseGame = true` で、確認中はゲームを止められる（2章）。

---

## 7. 汎用メニューとポーズ

### F10 → メニューで作る

1. 「新規 ID」に半角英字で始まる ID を入力し、「メニューを作成」を押します。最初は「閉じる」が1件入ります。既存の定義は「メニュー ID」で選びます。
2. 見出し、ゲーム停止、キャンセル可否、幅、行の高さを設定します。項目を選んで表示名と動作を設定します。確認文を入力すると決定の前に確認が入ります。
3. 「メニューをテスト」で下書きを開き、上下、Enter、Backspace またはマウスで試します。確認を取り消すと選択位置が戻ります。通知は履歴だけに残ります。子メニューには保存済みの定義を使います。
4. 「保存」でプロジェクト共有の定義を更新します。HUD の最上位の空パネルで入力ボタンとメニュー ID を指定し、HUD も保存します。HUD から「メニューデザイナで編集」で開けます。コードからは `OpenMenu("MainMenu")` で開けます。
5. 通常メニューは初回表示時にシーンへ登録されます。保存した変更を本編で確認するときはシーンを読み直してください。F10 で編集を終了すると未保存の下書きは破棄されます。

| 動作 | 結果 |
|---|---|
| EmitEvent | 必須引数のない Scene / Game イベントを発行します。「発行前に閉じる」がオフなら選択位置を保ちます。 |
| OpenMenu | 親を残して指定した子を開きます。参照する子から先に保存してください。 |
| Close | 現在のメニューを閉じます。 |
| CloseAll | シーンのメニューとポーズメニューを閉じます。 |

HUD から開く場合はパネルの位置と幅を使い、高さは項目数で決まります。ポーズ追加用の定義は項目だけを使い、見た目と停止設定はポーズ側に従います。プレビューは単独表示時の操作確認用で、HUD の配置やポーズ標準項目を含みません。

### シーンにメニューを登録する

[MenuDesc.h](../../ToyKit/include/KitUI/Menu/MenuDesc.h) の `MenuDesc` に項目を定義し、[IScene](../../ToyKit/include/KitScene/IScene.h) に処理を登録します。ゲーム側で入力やイベントを受けたときに `OpenMenu(id)` を呼びます。以下は `IScene` 派生クラスでの例です。

```cpp
void DefineUI() override
{
    using namespace toy::kit;
    // MainMenu と Inventory は保存済みのメニュー定義。bag は Game が保持する Inventory。
    RegisterMenuProvider("PlayerInventory", [this] {
        MenuContent content;
        for (const auto& stack : bag->Items())
        {
            const auto& item = *bag->Catalog().Find(stack.itemId);
            content.entries.push_back({item.id, item.name, "× " + std::to_string(stack.count),
                            item.description, item.icon});
        }
        return content;
    });
}

void ProcessInput(const toy::InputState& input) override
{
    if (input.Pressed(toy::Button::West) && !input.Down(toy::Button::L2) && OpenMenu("MainMenu")) return;
    IScene::ProcessInput(input);
}
```

- C++ 登録の EmitEvent 決定時はメニュー ID とイベント名を登録先に同期通知します。Cancel は通知せずに戻ります。`allowCancel = false` なら Cancel を無効にします。
- `closeMenu` の既定値は true です。false の場合、同じ一覧と選択位置を復元してから通知するので、子画面から戻ると元の項目が選択されています。
- 入力はメニューが占有します。`pauseGame` の既定値は false です。親が停止を要求していれば、子が false でも停止が続きます。
- `items` と `dynamic` は排他です。動的一覧は開くたびに供給元を呼び出し、0 件なら `emptyText` を表示します。Cancel で戻れる設定が必要です。供給元が未登録なら開けません。
- `MenuContentProvider` は `MenuContent` を返します。`entries` に行を格納し、`status` に一覧全体の状態を指定します。詳細一覧で `showStatus` をオンにすると、状態が空でないときに行番号の位置へ表示します。`showDisabledReason` をオンにすると、選べない行でもカーソルを合わせて `disabledReason` を読めます。[魔法メニュー](magic.md) での設定例も参照してください。
- `RegisterMenuProvider` の第3引数を省くと閲覧専用になります。指定する `MenuSelection` はメニュー ID と行 ID を受け取り、結果メッセージを文字列で返します。空文字なら操作案内を表示します。
- `DetailList` の `actionLabel` は決定操作の表示名です。`question` は選択行の表示名を `{label}` に展開します。空欄で確認を省略します。キャンセル時は通知しません。
- `refreshOnSelect` が true なら開いたまま供給元を再取得し、行 ID を基準に選択を復元して結果を表示します。行が消えた場合は同じ位置か末尾を選びます。false なら閉じてから通知します。[持ち物の例](inventory.md) を参照してください。
- 登録はシーン単位です。未登録の ID は保存済み定義を検索します。表示中のメニューは再度開けません。`IsMenuOpen(id)` は親も含めて判定し、`CloseMenu(id)` は最前面だけを閉じます。

[MenuDocument](../../ToyKit/include/KitUI/Menu/MenuDocument.h) が編集と競合検出を担当し、[MenuJson](../../ToyKit/include/KitUI/Menu/MenuJson.h) が `KitGear/Menus/<ID>.json` を型付きデータに変換します。保存済み HUD、既定の HUD、他のメニューから参照中の定義は削除できません。C++ の文字列や未保存の下書きからの参照は削除検査に含まれません。

### ポーズの標準プリセット

`GameFlow` が全シーン共通の設定を保持し、各シーンで最初に開くときに画面を作ります。表示と選択処理は汎用メニューと共通です。

### 有効にする（ゲーム全体）

`ConfigureGame` でシーンを登録し、次のように指定します。

```cpp
flow.EnablePauseMenu({.restart = true, .titleScene = "Title"});
```

項目の順番は再開、シーン固有の項目、ゲーム共通の `menuId` と `items`、やり直す、タイトルへです。やり直すには現在のシーン、タイトルへには遷移先の ID 登録が必要です。開閉ボタンの既定値は Start です。

ゲーム共通の定義 ID は `PauseMenuDesc::menuId` で指定します。`PauseMenuDesc::items` に直接 EmitEvent を登録する場合は `flow.EnablePauseMenu(desc, handler)` の第2引数が必須です。通知元の ID は `"pause"` です。設定に失敗すると false を返し、前の設定を維持します。

### 標準テーマとリザルト

`StandardUI::Menu()` は ToyKit のフォント、背景、選択色、決定音とキャンセル音を設定した `ChoiceListActor::Desc` を返します。色や幅は個別に変更できます。`decideSound` と `cancelSound` は空文字で無音になります。シーンでは `StandardFont(24)` で標準フォントを取得し、`ButtonLabel(toy::InputAction::Confirm)` で直近の入力機器に対応した決定キーを表示できます。

```cpp
// 登録済みのゲームシーンで一度だけ呼び出す。
ShowResult({.title = "CLEAR!", .retry = true, .titleScene = "Title"});
```

`ShowResult` は HUD を更新し、選択中はゲームを止めます。Cancel では閉じません。再挑戦だけなら `ShowResult()`、タイトルへ戻るだけなら `ShowResult({.retry = false, .titleScene = "Title"})` を使います。表示済み、項目なし、遷移先未登録の場合は false を返します。

### シーンごとの項目・ポーズ禁止（Scene）

`IScene` の2つの関数を override する。

```cpp
// このシーンの間だけ出す項目（「再開」の次に並ぶ）
std::vector<toy::kit::MenuAction> GetPauseMenuItems() override
{
    // mConfirm は DefineUI で生成した ConfirmDialogActor*。
    return {toy::kit::ConfirmedPauseItem(*mConfirm, "雪原へ移動", "雪原へ移動しますか？",
        [this] { RequestChange("Snow"); })};
}

// タイトル / ムービー等、ポーズさせないシーン
bool AllowsPause() const override { return false; }
```

`ConfirmedPauseItem` は確認中もメニューの選択位置を維持し、「はい」の場合だけ渡した処理を実行します。ダイアログはシーンが保持してください。

並び順は **再開 → シーンの項目 → ゲーム全体の項目**。

### 動き

- Start で開き、開いている間はゲームが止まる（2章の `pauseGame = true` と同じ）。
- **Start をもう一度押す / Cancel / 「再開」** で閉じて再開する。
- 項目を選ぶと、メニューが閉じてから `onSelect` が呼ばれる（再開してから処理される）。
- `closeMenu = false` の項目は、**メニューを開いたまま** `onSelect` が呼ばれる。確認ダイアログを
  メニューの上に重ねたいときに使う。「いいえ」ならメニューに戻り、「はい」でシーンを切り替えると
  メニューは自動で閉じる。
- メッセージや確認ダイアログなど、他の UI が入力を占有している間は開かない（会話中にポーズはできない）。
- シーンを切り替える（`RequestChange`）と、開いていたポーズメニューは自動で閉じる。

---

## 8. 配置（`UILayout`）

UI の座標は **[ゲームごとの仮想解像度](../reference/toylib/01-engine-core.md#ゲームごとの仮想解像度)（既定 1280×720）基準、左上原点、+Y が下** の論理座標。ウィンドウサイズが変わっても
自動でスケールされる。

配置は「画面のどこを基準に、どれだけずらすか」で指定する:

```cpp
toy::UILayout l;
l.anchor = toy::UIAnchor::Bottom;   // 画面の下中央を基準に
l.offset = Vector2(0, -20);         // そこから 20px 上
l.size   = Vector2(680, 180);       // 大きさ
```

- `anchor`：`TopLeft` / `Top` / `TopRight` / `Left` / `Center` / `Right` / `BottomLeft` / `Bottom` / `BottomRight`
- `pivot`：自分のどこを基準点に合わせるか。省略すると `anchor` と同じ
  （`Bottom` なら自分の下中央を、画面の下中央に合わせる）
- `offset`：+X 右 / +Y 下
- `stretch` + `stretchMargin`：横（または縦）を画面いっぱいに広げ、両端に余白をとる

```cpp
// 画面幅いっぱい（左右 40px あけて）、下端から 20px 上、高さ 180px
l.anchor        = toy::UIAnchor::Bottom;
l.offset        = Vector2(0, -20);
l.size          = Vector2(0, 180);
l.stretch       = toy::UIStretch::Horizontal;
l.stretchMargin = Vector2(40, 0);
```

右端・下端に付けたものは、アスペクト比の違う画面でも実際の画面の端に付く。

---

## 9. 見た目（背景・枠線・開閉アニメーション）

### 背景と枠線（`UIFrameStyle`）

各部品の `Desc.frame` で変える。テクスチャはコードで生成されるので、画像を用意する必要はない。

| 項目 | 内容 | 既定 |
|---|---|---|
| `bgColor` / `bgAlpha` | 背景の色・不透明度 | 濃紺 / 部品ごと（0.5〜0.85） |
| `radius` | 角の丸み（px）。0 で角丸なしの四角 | 8 |
| `lineWidth` | 枠線の太さ（px）。0 で枠線なし | 2 |
| `lineColor` / `lineAlpha` | 枠線の色・不透明度 | 薄いグレー / 0.9 |

```cpp
d.frame.bgAlpha   = 0.6f;
d.frame.radius    = 12;
d.frame.lineColor = Vector3(0.9f, 0.8f, 0.4f);   // 金色っぽい枠
```

### 開閉アニメーション（`UITransition`）

各部品の `Desc.transition` で変える。開くときは「フェード + 少し下から浮き上がる」、閉じるときはその逆再生。

| 項目 | 内容 | 既定 |
|---|---|---|
| `duration` | 秒数。0 以下でアニメーションなし | 0.15 |
| `ease` | 動きのカーブ（`toy::Ease::OutCubic` など。`OutBack` で少し行き過ぎて戻る） | `OutCubic` |
| `fadeFrom` | 開き始めの不透明度の倍率 | 0 |
| `slideFrom` | 開き始めのずれ（px） | (0, 16)。選択肢・確認ダイアログは (0, 8) |

閉じるアニメーション中はもう入力を手放している（ゲーム側に入力が戻っている）。見た目が消えきる前に
次の操作ができる。

---

## 10. 操作キー

キー割り当ては [InputConfig.json](../../ToyLib/Settings/InputConfig.json) の論理ボタンに従う。

| 論理ボタン | キーボード | 役割 |
|---|---|---|
| `Confirm` | Z | 決定 / メッセージを進める |
| `Cancel` | X、Esc | キャンセル / メッセージを閉じる / 確認ダイアログの「いいえ」 |
| 左右スティック・十字キー上下 | ↑ / ↓、W / S、I / K | 選択肢の移動 |
| 左右スティック・十字キー左右 | ← / →、A / D、J / L | はい / いいえ の切り替え |
| `Start` | Enter | ポーズメニューの開閉（有効にしたゲームのみ。7章） |

---

## 11. 自分で UI 画面を作る場合

既存の部品で足りない画面は、`toy::UIScreen` を継承して作る。最低限の形:

```cpp
class MyPanel : public toy::UIScreen
{
public:
    MyPanel(toy::Application* app) : UIScreen(app)
    {
        mFrame.Create(this, 900, 901);   // 背景 + 枠線
        // ... 中の部品を CreateComponent で作る ...
        SetLayout(layout);                // 配置
        SetVisible(false);                // 初期は非表示（自分で用意する関数）
    }

protected:
    void OnShow() override { SetVisible(true); }

    void OnLayoutChanged(const toy::UIRect& rect) override
    {
        mFrame.SetRect(GetLocalRect());
        // 中の部品は GetLocalRect()（左上が原点）を基準に SetOffset で並べる
    }
    void OnHidden() override { SetVisible(false); }

    void OnUIInput(const toy::UIInput& input) override
    {
        if (input.Cancel()) Hide();
    }

private:
    toy::UIFrame mFrame;
};
```

- 入力を下に流したい画面（HUD など）は `SetModal(false)` にする。
- 開いている間ゲームを止めたい画面は `SetPausesGame(true)` にする。雨や雲の動きを残すには `SetKeepEnvironmentRunning(true)` も指定する。標準 HUD の `DialogueBox` で開く会話にはこの設定が適用される。
- 後から開いた画面ほど手前に描かれる（UIStack に積んだ順に描画順が底上げされる）。部品の描画順は
  画面の中での前後だけを考えればよい。
- 一番上の画面になった / でなくなったときに `OnFocusGained()` / `OnFocusLost()` が呼ばれる。
- 角丸の四角が欲しいときは `NineSliceSpriteComponent` に
  `GetAssetManager()->GetRoundedRectTexture(半径)` を貼る。

---

## 12. 現状の制約

- **一時停止中も天候とポストエフェクトのアニメーションは動く**（実時間で動いているため。2章）。
- **UI 画面どうしの親子関係はない。** 画面の中の部品は `OnLayoutChanged()` で手で並べる。
- 選択肢付きメッセージの選択肢は、開いた時点の位置で固定される。表示中にウィンドウサイズが変わると
  メッセージに付いてこない（アスペクト比固定の現在の設定ではほぼ起きない）。
- `MessageBoxActor` のフォント既定値は使えない（3章の注意）。

### ロックオンの足元マーカー

HUD Designer の **Lock-on** で **Candidate**（候補）と **Locked**（確定）の画像を選ぶ。片方だけ **(None)** にしても、もう片方は表示できる。**Enabled** は共有先を含む HUD 全体の足元マーカーを切り替える。ロック操作や名札には影響しない。

**Width** と **Depth** はワールド単位、**Ground lift** は地面からの高さ。**Fit to Ground Plane** を有効にすると、地面より高く頭の高さ以下にある表示中の Plane / Ocean に頂点ごとに追従する。物理判定は変わらない。

**Only listed characters** がオフなら全候補、オンなら一覧の定義 ID のみが対象になる。空の一覧を有効にすると誰にも表示しない。OniTaiji で敵を追加するときは使用する各 HUD の一覧を確認する。見た目は Character Designer の **Preview HUD** と **Lock-on** で確認できる。[実行中の表示制御](LockOnMarkers.md) も参照。

HUD の JSON に直接指定する場合は、`lockOnMarkers` を `slots` と同じ階層に置く。次の例は Orc だけを対象にし、確定時だけ画像を表示する。

```json
{
  "version": 1,
  "id": "Field",
  "slots": [],
  "lockOnMarkers": {
    "locked": "Definitions/Textures/UI/lockon.png",
    "characters": ["Orc"]
  }
}
```

省略した場合の値は `HudLockOnMarkers` に従う。この例では幅と奥行きが各 5、高さが 0.2、地面追従は有効。対象一覧に同じ ID を複数書くと読み込みに失敗する。表示を一時停止して一覧を残すには **Enabled** をオフにする。

### HUD の名札スタイル

`HudLayoutDesc::nameBoards` は `HudNameBoards` 型。styles に名前付きの `NameBoardStyle` を登録し、defaultStyle で既定を、characters で定義 ID ごとの差分を指定する。空の ID は非表示を表す。Find は個別指定を優先する。Distance は scenes 内の対象シーンの設定、次に HUD の distance を使う。Rename は参照を同時に更新し、Remove は参照中のスタイルを削除しない。HudDocument 経由で HUD とともに検証・保存する。

HUD Designer の「名前表示 → 有効」で、その HUD を使う全シーンの名札をまとめて切り替える。設定は `nameBoards.enabled` に保存し、省略時は有効。無効にしてもスタイルと割り当ては保持する。特定の演出中だけ隠す場合は [Scene からの一括制御](ActorHUD.md) を使う。

「名前表示」で共有シーンを確認し、最大距離と薄くなる距離を編集する。最大距離 0 は無制限。「このシーンだけ距離を変更」で共有 HUD の距離をシーン単位で上書きできる。スタイルの新規 ID を入力して追加し、フォント・サイズ・色・黒縁・HP 併記を設定する。既定スタイルのほか、キャラクター ID を選択して個別のスタイルや非表示を割り当てられる。個別の割り当てを削除すると既定に戻る。
