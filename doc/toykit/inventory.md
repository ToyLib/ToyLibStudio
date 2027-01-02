# 持ち物と動的一覧

鬼退治では草原と雪原で **North**（キーボードの **V**）を押し、**持ち物** を **決定**（Z）で選びます。上下で説明を切り替え、**キャンセル**（X、Esc）で一階層戻ります。L2＋South は回復、Start はポーズです。鬼退治のプロローグでは、桃は収集用です。持ち物で説明と個数を確認できますが、使用や消費はできません。仲間の回復には魔法を使います。

## 回復演出

`CharacterRuntime::RequestEffect(id, target)` で、登録済みの技の飛翔体を対象に予約できます。PlayerSkills が更新と解放を担当します。戦闘とメニューの回復技は成功時に技の `projectile` を使います。

鬼退治ではメニュー魔法で実際に HP が増えたとき、操作を再開すると対象の周囲を Heal が旋回します。同じメニュー操作中に複数回回復しても、対象ごとに一つだけ表示します。戦闘中は `MagicAction::CanCast` で詠唱前に判定します。回復できる効果が一つもなければ MP を消費せず、再使用待ちも始まりません。詠唱開始後に中断した場合は従来どおり消費し、効果の適用に成功したときだけ演出を出します。

`PlayerSkills::CreateEffect(id, center)` は読み込み済みの飛翔体から演出用の `ProjectileEffect` を生成します。未登録の ID なら空を返します。呼び出し側で対象の現在位置を渡して更新し、終了時に解放します。演出自体は HP や MP を変更しません。

`TargetEffects::Request(id, handle)` は対象と演出 ID ごとに一件を予約します。`Update(dt, create)` で生成と追従を行い、対象が退場・敗北した場合や演出が終わった場合に解放します。`Empty()` で保留分を含む有無を確認し、`Clear()` で全件破棄できます。

## 桃を追加する仕組み

1. Asset Designer の Items で[桃](../../Game/OniTaiji/KitGear/Items/Peach.json)を開きます。名前、説明、アイコン、分類、所持上限、表示順を設定します。ID は初回保存で確定します。
2. [Object Designer](designers/object.md) で取得対象にアイテム ID を割り当てます。オブジェクトの配置 ID は個々の取得対象を識別し、アイテム ID は同種の所持数をまとめます。
3. Game は起動時に `ProjectDefinitions().Items()` で共有カタログを取得し、セッション用の `Inventory` を作ります。各フィールドはコンストラクタで受け取り、`BindInventory` で接続します。定義変更は次回起動時に反映されます。
4. 取得成功時に配置が消え、[イベント](../reference/toykit/04-kit-event.md)が発行されます。桃は999個までです。上限時には配置が残り、フェーズの取得回数も増えません。

草原で桃色に光る敵が落とす桃を拾い、雪原では東西の拠点制圧、山岳ではかがり火3基の点火で桃が1個ずつ地面に現れます。決定ボタンで拾うまで探索が続きます。各地の取得記録は仲間の加入とは別に保持し、再訪や敗北後の再挑戦では重複して入手できません。草原で取得後に敗北すると犬丸戦から、犬丸加入後に戻ると師匠との会話から再開します。鬼ヶ島では三陣の撃破と3地域の桃が開門条件です。桃は消費せず、タイトルに戻ると取得記録と所持品がリセットされます。セーブにはまだ対応していません。

## 定義と状態

ToyKit の [ItemDesc](../../ToyKit/include/KitGameplay/Item/ItemDesc.h) が定義を表し、[ItemJson](../../ToyKit/include/KitGameplay/Item/ItemJson.h) が JSON 変換と読み込みを担当します。Gear は [ItemDocument](../../ToyKit/include/KitGameplay/Item/ItemDocument.h) 経由で編集します。外部変更があると保存を拒否し、保存済みオブジェクトから参照されるアイテムは削除できません。

[Inventory](../../ToyKit/include/KitGameplay/Item/Inventory.h) の `Count`、`Has`、`CanAdd` で照会します。`Add` と `Remove` は未定義 ID、非正数、上限超過や不足で false を返し、個数を変更しません。`Items()` は所持中の項目を sortOrder、ID の順に返します。直接の増減や `Clear()` はフィールドの取得イベントを発行しません。

## 使用効果を編集する

Asset Designer で「使用可能」をオンにし、「効果の種類」と「効果量」を設定します。「使用時に消費」をオンにすると、使うたびに1個減ります。「効果を追加」で行を増やせます。種類を変更すると、その種類の初期値に戻ります。「HP回復」と「MP回復」を組み合わせられます。同じ種類の効果は合算して一度に適用します。使用不可の収集品は「使用可能」をオフにします。

`ItemDesc::use` は任意です。指定する場合は `consume` と1件以上の `effects` が必要です。現在の効果は `HealHP` のみで、`amount` は正の整数です。未対応の効果や不正な値を含む定義は保存・読み込みの段階で拒否します。

[ItemUse API](../../ToyKit/include/KitGameplay/Item/ItemUse.h) は所持品、アイテム ID、対象の Character を受け取ります。以下は使用効果を設定した仮のアイテム Potion の例です。

```cpp
using namespace toy::kit;
const bool enabled = item_use::CanUse(bag, "Potion", player) == ItemUseResult::Success;
// 決定時には Use が現在の状態でもう一度判定する。
const auto report = item_use::Use(bag, "Potion", player);
const double hp = report.effects.Amount(GameplayEffectType::HealHP);
const double mp = report.effects.Amount(GameplayEffectType::HealMP);
```

| 結果 | 動作 |
|---|---|
| Success | 対象の最大値を上限に回復。消費設定は効果数にかかわらず1回適用 |
| NotOwned | 未所持 |
| NotUsable | 使用設定なし |
| InvalidTarget | 効果に必要な HP 情報や MP リソースがない、または戦闘不能 |
| NoEffect | 指定した回復先がすべて満タン |

`ItemUseReport::result` は使用結果です。`effects` は技と共通の `effect::AppliedEffects` で、同じ種類の効果を合計した実適用量を保持します。`Amount` の戻り値は `double` です。自然回復後の MP が 87.5 / 100 なら、20 の MP 回復で実際に増えた 12.5 を取得できます。例えば HP があと 5 で満タンなら、合計 15 の回復効果を使っても取得する値は 5 です。失敗時の `effects.amounts` は空で、未適用の種類に対して `Amount` は 0 を返します。効果の検証と適用は[回復魔法](magic.md)と共通です。失敗時に HP、MP と所持数は変わりません。鬼退治では使用できない行でも説明を読めます。成功すると Game 側が HUD を更新し、[使用イベント](../reference/toykit/04-kit-event.md)を送ります。イベントの購読側で同じアイテムを再度消費しないでください。

## Menu Designer で一覧を作る

[MainMenu](../../Game/OniTaiji/KitGear/Menus/MainMenu.json) の静的な項目から OpenMenu で [Inventory](../../Game/OniTaiji/KitGear/Menus/Inventory.json) に遷移します。HUD のポーズ追加項目にも静的メニューを指定し、動的一覧には OpenMenu で移動します。

一覧では供給元に `PlayerInventory`、レイアウトに `DetailList` を選びます。表示行数、空のときの文言、アイコン、値、説明の表示を調整できます。プレビューはサンプル行で空状態とスクロールを確認できます。ゲームの所持品や選択処理には触れません。

Inventory の決定操作は「対象を選ぶ」です。確認文「{label}に使いますか？」は PartyTarget に設定します。「決定後も開いたまま再取得」をオンにすると、決定後に所持数と使用可否が更新されます。最後の1個を使い切るとその行が消えます。プレビューでの決定はログに記録されます。

実行時は [Game 側の登録処理](../../Game/OniTaiji/src/Field/FieldMenu.cpp) が開くたびに所持品を汎用の `MenuEntry` に変換します。別の一覧を作るときも同じ[メニュー API](ui.md)で供給元を追加できます。
