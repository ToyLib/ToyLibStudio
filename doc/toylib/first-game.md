# 1　10 秒のゲームを起動する

[RAW 目次](README.md) · [完成コード](CatchBar/Entry.h)

白い棒の中心が青い帯に入ったら **Space** を押します。10 秒以内に 3 回成功すると緑、時間切れなら赤です。終了後に Space でやり直せます。

## 作品を追加する

1. [既存作品を起動](../setup/launcher.md)できたら、ランチャーを終了します。
2. `Sandbox/CatchBar/` を新規作成し、[Entry.h](CatchBar/Entry.h) をそこにコピーします。同名の作品がある場合は上書きせず、別の ID にして名前空間の末尾も揃えます。
3. リポジトリ直下からランチャーを開き、「ゲーム」一覧で CatchBar を選択。終了して [再ビルド](../setup/launcher.md) し、**Catch Bar** を起動します。

表示名に空白があっても、フォルダと `game_entry::CatchBar` の ID は一致させます。`Application` が起動時のクラス、`VirtualWidth` と `VirtualHeight` は UI 用の仮想解像度です。

## 四角を組み立てる

[InitGame](CatchBar/Entry.h) で `GetActorManager()->Create` が表示の土台となる Actor を一つ作ります。`box` はその上に SpriteComponent を足す関数です。各部品は Actor が管理します。返されたポインタを自分で解放する必要はありません。

1. `GetWhite1x1Texture()` の白い 1 ピクセルを貼ります。外部素材は不要です。
2. `SetScale(w,h)` で引き伸ばし、`SetColor` で RGB の各成分を 0〜1 の範囲で指定します。
3. 左上から右へ X、下へ Y が増えます。`SetOffset` で置きます。描画順を背景 100、棒 103 にして手前に重ねます。

上の黄色が残り時間、下の緑が得点です。まず全く操作せず赤になることを確認し、次に 3 回成功させてください。

**試す**　棒の高さを 120 から 60 に変えます。上端が同じ位置に残ったら、Y を 300 から 330 にして青い帯の中央に戻します。変更のたびに再ビルドします。

[次へ　入力とルール](rules.md)
