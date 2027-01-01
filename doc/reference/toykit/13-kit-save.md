# KitGameplay/Progress と KitCore/Save

[Progress](../../../ToyKit/include/KitGameplay/Progress/Progress.h) にシーン ID、節目、取得済みのフラグをまとめます。[SaveData](../../../ToyKit/include/KitCore/Save/SaveSlot.h) はこの進行と Inventory::Items() を保持します。作品固有の節目とフラグへの変換は作品側で行います。

SaveDirectory(game) は SDL のユーザー別保存先を返します。WriteSave と ReadSave は形式バージョン 1 のファイルを扱い、不正データや入出力失敗を例外で通知します。既存ファイルの更新にはバックアップを使います。RestoreItems は定義と上限を確認し、全件成功した場合だけ所持品を置き換えます。

OniTaiji はフィールドのメニュー「記録する」でシーン入場時の記録を entry.json に保存します。タイトルの「つづきから」で読み込みます。1枠で、戦闘途中の HP、位置、再生中の演出は保存しません。F9 の直接開始時は記録できません。

## KitGameplay/Quest と調査

[QuestProgress](../../../ToyKit/include/KitGameplay/Quest/Quest.h) は目標の ID ごとに完了状態を保持します。QuestObjective に操作文、ヒント、XZ 判定半径、完了時にクエストを終えるかを指定します。Next は未達成の先頭、Nearby は範囲内の未達成目標を定義順で返します。会話成立後に Complete で確定し、Completed の ID を保存します。OniTaiji では村の手がかりを任意の順で調査でき、お婆さんの発見で終了します。
