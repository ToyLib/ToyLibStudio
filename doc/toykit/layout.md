# 2　師匠を移動する

[ToyKit Gear 目次](README.md) · [初期配置](../../ToyKit/Templates/Starter/KitGear/Scenes/Run/Layout.json)

目的は、コードの判定座標を書き換えずに、ゴールまでの道のりを長くすることです。

1. ランチャーの設定で [開発者モード](../reference/toylib/12-engine-developer.md) を有効にし、MyGame を起動します。
2. **F10 → Layout** を開き、Player と NPC の Master を探します。変更前の座標を控えます。
3. Master を選び、まず X だけを 2 ほど変えます。地面の範囲内で、Player から十分離れた場所にします。type は Master のままにします。
4. **Save JSON + restart** で確定します。未保存で F10 を閉じると編集内容を失うので注意してください。
5. 元の場所と新しい場所で画面の決定ボタンを押し、判定が師匠に追従したか確かめます。終了してもう一度起動し、位置が残っているかも確認します。

## 困ったとき

- 開かないときは開発者モードとゲーム側のフォーカスを確認し、画面遷移が終わってから押します。
- `Layout の Player と Master を確認してください` と表示されたら、Player の Toby と NPC の Master を確認します。見た目だけの小物を置いても NPC の判定は発生しません。
- 確認するファイルは作品の `KitGear/Scenes/Run/Layout.json` です。ビルド先のコピーとソースの保存先を区別します。

[次へ　演出を足す](designers/README.md)
