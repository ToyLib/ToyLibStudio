# 持ち物と動的一覧

鬼退治では草原と雪原で **X**（キーボードの **C**）を押し、**持ち物** を **A**（Z）で選びます。上下で説明を切り替え、**B**（X）で一階層戻ります。L2＋X は回復、Start はポーズです。持ち物は閲覧専用です。

## 桃を追加する仕組み

1. Asset Designer の Items で[桃](../../Game/OniTaiji/KitGear/Items/Peach.json)を開きます。名前、説明、アイコン、分類、所持上限、表示順を設定します。ID は初回保存で確定します。
2. [Object Designer](designers/object.md) で取得対象にアイテム ID を割り当てます。オブジェクトの配置 ID は個々の取得対象を識別し、アイテム ID は同種の所持数をまとめます。
3. Game は起動時に `LoadItemCatalog(paths)` で定義を読み、プレイ中の `Inventory` を `BindInventory` で各フィールドに渡します。定義変更は次回起動時に反映されます。
4. 取得成功時に配置が消え、[イベント](../reference/toykit/04-kit-event.md)が発行されます。桃は999個までです。上限時には配置が残り、フェーズの取得回数も増えません。

草原に戻ると桃は再配置されます。中ボス出現にはそのフェーズで3回取得する必要があります。所持数は雪原へ引き継ぎ、タイトルに戻るとリセットします。使用効果とセーブは未実装です。

## 定義と状態

ToyKit の [ItemDesc](../../ToyKit/include/KitItem/ItemDesc.h) が定義を表し、[ItemJson](../../ToyKit/include/KitItem/ItemJson.h) が JSON 変換と読み込みを担当します。Gear は [ItemDocument](../../ToyKit/include/KitStudio/ItemDocument.h) 経由で編集します。外部変更があると保存を拒否し、保存済みオブジェクトから参照されるアイテムは削除できません。

[Inventory](../../ToyKit/include/KitItem/Inventory.h) の `Count`、`Has`、`CanAdd` で照会します。`Add` と `Remove` は未定義 ID、非正数、上限超過や不足で false を返し、個数を変更しません。`Items()` は所持中の項目を sortOrder、ID の順に返します。直接の増減や `Clear()` はフィールドの取得イベントを発行しません。

## Menu Designer で一覧を作る

[MainMenu](../../Game/OniTaiji/KitGear/Menus/MainMenu.json) の静的な項目から OpenMenu で [Inventory](../../Game/OniTaiji/KitGear/Menus/Inventory.json) に遷移します。HUD のポーズ追加項目にも静的メニューを指定し、動的一覧には OpenMenu で移動します。

一覧では供給元に `PlayerInventory`、レイアウトに `DetailList` を選びます。表示行数、空のときの文言、アイコン、値、説明の表示を調整できます。プレビューはサンプル行で空状態とスクロールを確認できます。ゲームの所持品や選択処理には触れません。

実行時は [Game 側の登録処理](../../Game/OniTaiji/src/GameApp.cpp) が開くたびに所持品を汎用の `MenuEntry` に変換します。別の一覧を作るときも同じ[メニュー API](ui.md)で供給元を追加できます。
