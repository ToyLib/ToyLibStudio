# KitUI/HUD のレイアウト JSON（v1）

HUD Designer とゲームが共有する配置データです。1 ファイルは 1 レイアウトで、保存先は `Game/<ゲーム名>/KitGear/HUDs/<ID>.json` です。実例は [OniTaiji の Field.json](../../../Game/OniTaiji/KitGear/HUDs/Field.json) にあります。F10 の HUD タブで表示枠を編集できます。OniTaiji の Field と Snow ではステータスパネル、HP、MP、魔法ゲージ、時計が枠に追従します。Field の操作案内と会話ボックスも同じ配置を使い、それぞれ通常の表示条件を満たしたときに確認できます。

[HudDocument](../../../ToyKit/include/KitUI/HUD/HudDocument.h) はシーンの割り当てと配置の原文を管理します。`Reload` 後に `Baseline()` のコピーを編集し、`Save` に渡します。割り当てを `Assign` で変更した後は `Reload` で新しい配置を取得します。

## メニューの参照

最上位の空パネルの `HudMenu` は起動ボタンと `id` を持ちます。シーン固有のポーズ追加項目は `HudLayoutDesc::pauseMenu` で指定します。F10 の HUD から参照先を選び、[メニューデザイナ](../../toykit/ui.md) で項目を編集します。HUD の保存時には参照先の存在と循環を検査します。

## 定義、読み書き、表示

| 担当 | API |
|---|---|
| [HudLayoutDesc](../../../ToyKit/include/KitUI/HUD/HudLayoutDesc.h) | `Validate()` で ID と各スロットを検証し、`Resolve()` で親子の配置を計算します。作品の既定値は `ValidateSlots()` で HUD 自体の ID を省略できます。 |
| [HudJson](../../../ToyKit/include/KitUI/HUD/HudJson.h) | `LoadHudAssignment` で割り当てと配置ファイルのパスを解決し、`ReadAssignedHud` で検証済みの配置と原文を取得します。ゲームから配置だけを取得する場合は `LoadSceneHud` を使います。 |
| [HudBindings](../../../ToyKit/include/KitUI/HUD/HudBindings.h) | `SetLayout` で配置を反映し、ウィジェットの更新、表示判定、画面サイズの変更を処理します。メッセージ枠の見た目は `ApplyHudMessageStyle` で反映します。 |

`IScene::ReloadDefinitions(SceneReloadScope::Hud)` は、C++ で `SetHudLayout` を呼んだシーンではその定義を再適用します。ファイルから読み込む場合、シーンと同名の既定 HUD が未作成なら空の配置を使います。割り当てや配置の JSON が不正な場合、または指定した共有 HUD が見つからない場合は `false` を返し、表示中の配置を維持します。F10 の編集を閉じるときに再読み込みが失敗した場合は、直近に読み込みまたは保存に成功した配置に戻します。

## 標準HUDと予約ID

HUD Designer の **標準HUDを追加** から選ぶと画面の下部に配置されます。選択中の親にかかわらず画面直下に追加され、後から親や位置、外観を変更できます。各 ID は子を含めて一つだけ配置できます。

| 項目 | 予約ID | 固定の型 | 動作 |
|---|---|---|---|
| 操作案内 | `InteractionHint` | Text | 操作対象の案内を表示します。対象がなければ非表示です。フォント、色、文字の影を変更できます。固定文と時計は指定できません。 |
| 会話枠 | `DialogueBox` | MessageBox | 台本を再生すると会話と選択肢を表示します。台本の開始条件は [Scene Slot](07-kit-scenario.md#配置したnpcに話しかける) などで設定します。 |

[StandardHud::Catalog()](../../../ToyKit/include/KitUI/HUD/StandardHud.h) は表示名と初期配置を返し、Gear が表示名を翻訳します。`StandardHud::Slots()` が初期配置の一覧、`StandardHud::Find(id)` が予約 ID に対応するテンプレートを返します。C++ では必要なテンプレートをコピーして配置します。両方を使う例は `SetHudLayout({"Field", StandardHud::Slots()});` です。`HudLayoutDesc::Find(id)` は現在の配置を子まで検索します。

会話の Scene Slot または演出用の会話を登録したシーンで会話枠がない場合は、Check とロード時に警告します。操作案内は任意です。予約 ID への手動バインドはできません。HUD から操作案内を外しても操作は可能です。会話枠を外すと再生中の会話を中断し、再配置するまで `IScene::Dialogue()` は `nullptr` を返します。通常の Text と MessageBox に任意の ID を付けた場合は自動接続されません。

## ゲームの値を表示する

`Hud().BindText(id, ...)` と `Hud().BindGauge(id, ...)` は、それぞれ Text と Gauge の自動生成部品を要求します。起動時と Check で ID、型、Create widget を確認します。編集で部品が消えたり別の型になったりすると更新を休止し、部品が戻ると現在の値を表示します。[登録例](../../toykit/ui.md) を参照してください。

`Hud().ShowPanelWhen(id, condition)` は自動生成パネルの表示条件を設定します。条件が偽の間は背景と子スロットをまとめて隠します。再表示時には子の表示条件も反映されます。条件の解除には `ShowPanelWhen(id, {})` を使います。

## F10 → HUD の使い方

1. 開発者モードでゲームを起動して **F10 → HUD** を選びます。操作パネルは標準では別ウィンドウに表示され、ゲームは一時停止します。OniTaiji の **Field** では画面右下のステータス枠などを確認できます。
2. ゲーム画面の枠をドラッグして移動します。選択中の枠の四隅と各辺の中央にあるハンドルでサイズを調整します。重なった位置では選択中の枠を優先し、未選択なら面積の小さい枠を拾います。空白をクリックすると選択を解除します。
3. **Slots** の一覧から親パネルや子を直接選べます。親を動かすと子も追従します。**Inspector** で Anchor、Offset、Size を数値指定できます。**IDs** をオフにすると選択枠だけに ID と寸法が表示されます。
4. 新規の枠は **Screen** を選び、種類と ID を指定して **+ Slot** で追加します。Panel、Image、MessageBox の選択中は **+ Child** でその子に追加します。保存ファイルがないシーンでも有効なシーン ID があれば開始できます。
5. **Save HUD** で `KitGear/HUDs/<HUD ID>.json` に保存します。既存ファイルは連番のバックアップを残し、外部で変更された場合は上書きしません。**Reload** は HUD だけを読み直します。タブを移動しても下書きは残りますが、F10 やウィンドウを閉じると未保存の変更は破棄されます。

画面内表示では **Tab** で操作パネルだけを隠せます。**Guides** がオンなら、パネルに隠れていた場所でも枠の選択・移動やハンドルでのリサイズを続けられます。もう一度 **Tab** を押すと、選択と下書きを保ったままパネルが戻ります。

HUD の位置とサイズは [Entry.h で指定したゲームの仮想解像度](../toylib/01-engine-core.md#ゲームごとの仮想解像度) を基準に保存します。枠の描画とドラッグはゲーム座標に合わせ、ハンドルやラベルはツールの倍率で表示します。

HUD の保存は Stage と Layout から独立しています。シーン再起動を伴う保存や再読み込みの前に、HUD タブで保存または変更の破棄を済ませてください。

## 別のシーンで HUD を使う

1. 割り当てたいシーン（例、Snow）で **F10 → HUD** を開きます。編集中の変更があれば、先に **Save HUD** または **Reload** を選びます。
2. 上部の一覧で既存の HUD（例、Field）を選び、**Assign HUD** を押します。割り当てはすぐに保存され、ゲーム画面に反映されます。
3. 元に戻すには **Snow (Scene Default)** を選んで **Assign HUD** を押します。元の `Snow.json` は残っています。

共有中に **Save HUD** を押すと、参照中の HUD ファイルを更新します。他のシーンにも次回読み込み時に反映されます。割り当て先に同じ ID と型の UI があるときにその配置を使います。会話用の MessageBox が登録されていない場合、子の背景画像はゲーム中は隠れ、HUD 編集中のみ確認できます。

割り当て先の `KitGear/Scenes/Snow/HUD.json` に `{"version": 1, "hudID": "Field"}` を保存します。HUD ID は `KitGear/HUDs` 直下のファイル名から拡張子を除いた値です。割り当てがないシーンでは従来どおりシーン名と同名の HUD を使います。

## 親子関係を変更する

**Slots** で子にしたい枠を親にする Panel、Image、MessageBox にドラッグするか、**Inspector → Parent** で親を選びます。**Screen** に戻すと親を解除できます。自分自身や子孫は親にできません。

たとえば、背景画像 `MboxPics` を `DialogueBox` にドロップすると、現在の画面上の位置とサイズを保ったまま子になります。その後は会話枠を動かすと背景も追従し、サイズ変更時は子の Anchor と Stretch が適用されます。親が非表示になると子孫も非表示になります。親が再表示されると、各部品自身の表示条件が適用されます。通常プレイでは Field の `MboxPics` は会話中だけ表示されます。HUD タブでは配置を確認できるよう、非表示の親の下にある Image も表示します。タブを離れるかエディタを閉じると、通常の表示条件に戻ります。`drawOrder` は各画像で独立して指定します。

## 会話枠を画像でデザインする

MessageBox を選び、Inspector の **Default Background**（標準背景）と **Default Border**（標準枠線）を個別に切り替えます。例えば子画像で枠を描く場合は背景だけをオンにします。どちらをオフにしても本文、送りマーク、選択肢、子画像はそのまま表示されます。

`showBackground` と `showBorder` の既定値はオンです。オフにした項目だけを JSON に保存します。

### 本文のプレビュー

HUD タブで MessageBox を選ぶと **Sample Text** の先頭ページをゲーム画面に表示します。サンプルは自由に書き換えられ、シナリオや HUD ファイルには保存されません。表示には OniTaiji の Field と同じ 24 px のフォントと MessageBox の改行・改ページ処理を使います。別の枠を選ぶか HUD タブを離れるとサンプルは消えます。

- **Padding L/T** と **Padding R/B** は左・上・右・下の余白です。折り返し幅とページ行数が変わります。初期値は各 16 px です。
- **Text Offset X/Y** は折り返し幅を保ったまま本文を移動します。右と下が正方向です。黄色のガイドが本文領域です。大きくずらすと枠外にも移動できます。
- **Save HUD** で余白を `padding.topLeft` と `padding.bottomRight`、位置の補正を `textOffset` に保存します。

シーンで新しく生成するときは `mBox = CreateHudMessageBox("MessageBox", box);` と書きます。第1引数はHUDのプレースホルダーID、第2引数は省略可能な `MessageBoxActor::Desc` です。既存のActorを使う場合は `Hud().BindMessageBox("MessageBox", mBox);` で紐付けます。

どちらもHUDの位置、サイズ、背景、枠、文字の余白を反映します。対応するIDがない場合は紐付け時の矩形を使います。子画像はMessageBoxが開いていて有効な間だけ表示されます。独自の表示条件や配置処理が必要な場合は、コールバックを渡す形式の `BindMessageBox` も使えます。

## 画像を重ねる

1. **Screen** または親にする枠 を選択し、種類を **Image** にして ID を入力します。**+ Slot** または **+ Child** で 128×128 の枠を作ります。
2. **Texture** で `KitGear/Textures/` 以下の PNG、JPEG、BMP を選びます。サブフォルダも対象です。ファイルを追加したら **Refresh** で候補を更新できます。**(None)** は画像だけを外し、枠は残します。
3. **Draw Order** は大きいほど手前です。初期値は 100 です。OniTaiji のステータス背景は 90、ゲージの下地は 91、残量は 92、文字は 93 です。背景より奥なら 89、文字より手前なら 94 など、重なりを明確にしたい画像には異なる値を指定します。子の描画順も画面全体で比較します。
4. 画像は枠の幅と高さに合わせて伸縮します。**Guides** をオフにすると編集枠を隠して確認できます。再びオンにするとドラッグ操作ができます。重なった画像は **Slots** の一覧から個別に選べます。
5. **Save HUD** を押すと通常のゲーム画面にも反映されます。Image はシーン側で自動描画され、個別の `Hud().Bind` は不要です。

```json
{
  "id": "StatusIcon",
  "type": "Image",
  "layout": { "anchor": "TopLeft", "offset": [12, 12], "size": [48, 48] },
  "texture": "Definitions/Textures/UI/lockon.png",
  "drawOrder": 94
}
```

### 9スライス

**Image** を選択し、Inspector の **9-Slice** をオンにします。四隅を保ったまま上下の辺は横方向、左右の辺は縦方向、中央は両方向に伸縮します。既存の画像は初期状態で通常表示です。

- **Border L/T** と **Border R/B** は元画像の左・上・右・下からの分割幅です。たとえば `MboxPics` では各 24 px から試せます。
- **Corner Scale** は画面に描く枠の太さの倍率です。1.0 で元画像の 1 px が論理座標の 1 px に対応します。黄色の線が描画先の分割位置です。
- 元画像に中央部分が 1 px も残らない設定では通常表示に戻ります。表示先が四隅の合計より小さい場合は左右・上下の比率を保って縮めます。

Image の JSON に `"nineSlice": {"enabled": true, "border": [24, 24, 24, 24], "cornerScale": 1.0}` を指定できます。配列は左、上、右、下の順です。

## 表示枠の定義

```json
{
  "version": 1,
  "id": "Field",
  "slots": [
    {
      "id": "PlayerStatus",
      "type": "Panel",
      "layout": { "anchor": "BottomRight", "offset": [-20, -20], "size": [340, 98] },
      "children": [
        {
          "id": "PlayerHP",
          "type": "Gauge",
          "layout": { "offset": [12, 9], "size": [316, 26] },
          "label": "HP"
        }
      ]
    }
  ]
}
```

`id` はルートではレイアウト名、各スロットではゲームが表示先を指定するための名前です。スロットの ID は親子を通じてレイアウト内で一意です。パネルを移動しても子の ID は変わりません。

| type | 表示枠の単位 | ゲーム側が渡す内容の例 |
|---|---|---|
| Panel | 複数の枠をまとめる親。子は `children` に配置 | ステータス全体の表示・非表示 |
| Gauge | ラベル、バー、数値を含む 1 行。固定の見出しは任意の `label` | HP と最大 HP、魔法の回復率と準備状態 |
| Text | 文字列の領域 | 時刻、操作案内 |
| MessageBox | 会話やナレーションの領域 | シナリオのセリフ |
| Image | 画像を 1 枚表示する領域 | JSON の `texture` と `drawOrder` を使用 |

現在値や会話本文は保存しません。ゲージのデータソース、警告色、しきい値、準備状態の文言はウィジェットに保存します。

## 文字の影

HUD Designer で Text を選び、**文字の影** をオンにすると黒い影が付きます。通常の Text では部品の自動生成を有効にしてください。操作案内は最初から影がオンです。

- **影の濃さ** は 0（透明）から 1（不透明）までで、初期値は 0.8 です。
- **影の位置 X/Y** は文字からのずれです。各軸とも −16384〜16384 の範囲で、初期値は 2 です。右と下が正方向です。左上に付けるには両方を負にします。
- 文字が表示されている間は変更をプレビューできます。影をオフにして保存しても、調整した濃さと位置は残ります。

C++ では `HudWidgetStyle::shadow`（`HudTextShadow`）で指定します。保存データでは Text の `widget` に `"shadow": {"enabled": true, "opacity": 0.8, "offset": [2, 2]}` を指定します。省略すると影は付きません。

## widget

Panel、Text、Gauge の枠に `widget` を追加すると ToyKit が部品を生成します。同じ ID を C++ で登録した場合はそちらを優先します。

| C++ の指定 | JSON の指定 | 動作 |
|---|---|---|
| `widget` を省略 | キーなし | 枠だけを配置 |
| `slot.widget.emplace()` | `"widget": {}` | 標準スタイルの部品を生成 |
| Text の `slot.widget->text = ""` | `"widget": {"text": ""}` | 固定文として空文字を指定 |

Kit と Gear は保存時に既定のフォント、サイズ、白色、不透明度を省きます。次の例は標準スタイルの Text に固定文を設定します。

```json
{
  "widget": {
    "text": "星を集めよう"
  }
}
```

- `color` は各成分が 0〜1 の RGB です。Gauge では塗りつぶし色になります。
- Panel では `alpha`（0〜1）で不透明度を指定できます。
- Text と Gauge では `font` と `fontSize`（1〜256）を指定できます。省略時は ToyKit の標準設定を使います。
- Text の固定文は `widget.text` に書きます。ゲームから随時更新する場合は省略します。Gauge のラベルは枠直下の `label` に書きます。
- Image と MessageBox には `widget` を指定できません。

### Gauge の widget.source

| JSON | 取得する値 |
|---|---|
| `{"type":"PlayerHP"}` | 現在のプレイヤーの HP と最大 HP |
| `{"type":"PlayerResource","resource":"MP"}` | リソースの残量と最大値 |
| `{"type":"PlayerCooldown","resource":"MP"}` | リソースを共有する技の再使用までの進捗（0〜1） |

`resource` にはキャラクター定義のリソース ID を使います。対象がない間はゲージを非表示にします。同じ ID に明示的な `BindGauge` がある場合はその値を優先します。`source` も `BindGauge` もない自動生成ゲージは、ラベルと背景を含めて非表示になります。

## layout

座標は [UILayout](../../../ToyLib/include/UI/UILayout.h) の論理ピクセルで、右が +X、下が +Y です。最上位は画面、子は直近の親枠 が基準です。

| キー | 内容 | 省略値 |
|---|---|---|
| size | 正の幅と高さ | 必須 |
| anchor | 親の基準点 | TopLeft |
| pivot | 自分の基準点 | anchor と同じ |
| offset | 基準点からの移動量 | [0, 0] |
| stretch | None、Horizontal、Vertical、Both | None |
| stretchMargin | 伸縮する軸の左右、上下それぞれの余白 | [0, 0] |

基準点は TopLeft、Top、TopRight、Left、Center、Right、BottomLeft、Bottom、BottomRight の 9 種類です。伸縮する軸では親の寸法から両端の余白を引き、offset を加えて配置します。

## シーンでの利用

`IScene` は `DefineUI()` の完了後、シーン ID に対応する JSON を読み込みます。シーン初期化時に `Hud().Bind` で表示枠に処理を登録します。

```cpp
Hud().Bind("Clock", toy::kit::HudSlotType::Text, {Vector2(1100, 10), Vector2(160, 32)},
    [text](const toy::UIRect& rect, const std::string&) {
        text->SetOffset(Vector3(rect.Left(), rect.Top(), 0));
    });
```

コールバックの引数は解決した矩形とラベルです。第 5 引数に部品自身の表示条件を返す関数、第 6 引数に親の条件も含めた表示状態を反映する関数を指定できます。参照する表示部品はシーン終了まで保持してください。Image と `widget` 付きの枠を除き、未登録の枠はゲーム内に部品を生成しません。JSON がない場合、ID がない場合、型が違う場合は登録した既定の矩形が使われます。

F10 の HUD で編集中の変更はゲームにプレビューされます。エディタを閉じるとディスクから再読み込みするため、保存済みの配置だけが残ります。画面の論理サイズが変わった場合も配置を再計算します。

## 読み込みと座標の取得

```cpp
#include "KitUI/HUD/HudJson.h"

const toy::kit::DefinitionPaths paths(*app.GetAssetManager());
auto hud = toy::kit::LoadSceneHud(paths, "Field");
const auto rects = hud.Resolve(toy::GetUIRootRect(renderer));
const auto& hp = rects.at("PlayerHP");
```

画面の論理サイズが変わったら再計算します。1280×720 ではパネル左上が (920, 602)、HP 行の左上が (932, 611) になります。右端と下端からの余白はどちらも 20 です。

`ParseHudLayout` は JSON 文字列を読み込み、`HudLayoutJson` はレイアウトを JSON 文字列に戻します。バージョン違い、ID の重複、未知の種類、不正な寸法などは例外になります。未定義の追加フィールドは書き戻し時に保持されません。
