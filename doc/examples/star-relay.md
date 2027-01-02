# Star Relay を3つの方法で作る

[マニュアル目次](../README.md) · [作品別の資料](README.md)

**星を1個増やしたら、師匠は8個目と9個目のどちらで現れるでしょうか。** 同じ星集めゲームを3通りに変更して、星の配置とクリア条件がどこでつながるかを調べます。最初の実習で変えるのは座標だけです。

| ランチャーの作品 ID | 最初に開く場所 | この版で学べること |
|---|---|---|
| [StarRelayRaw](../../Game/StarRelayRaw/README.md) | [GameApp.cpp](../../Game/StarRelayRaw/GameApp.cpp) の `locations` | ToyLib で星を作り、拾った数を自分で数える |
| [StarRelay](../../Game/StarRelay/README.md) | [RunScene.cpp](../../Game/StarRelay/Scenes/RunScene.cpp) の `MakeRunLayout` | ToyKit に配置とゲームの進行条件を C++ で渡す |
| [StarRelayGear](../../Game/StarRelayGear/README.md) | [Layout.json](../../Game/StarRelayGear/KitGear/Scenes/Run/Layout.json) の `Star01` | Gear で配置を編集し、設定ファイルや Lua と C++ のつながりを追う |

各作品の README に起動手順、実習、テストがあります。1作品だけを選んでも完結します。Raw は作品内の Assets、ToyKit と Gear は ToyKit の標準素材を使い、ゲーム固有のコードはそれぞれの作品内にあります。コードを開いたら、表の関数名や ID をファイル内検索してください。

## まず3版を起動する

1. [環境構築](../setup/README.md) を済ませ、リポジトリ直下（`Game` と `doc` がある場所）から[ランチャー](../setup/launcher.md)を開きます。
2. 試す作品にチェックを入れ、ランチャーを終了します。下表の再ビルドを1回実行し、ランチャーを開き直します。
3. 1作品ずつ遊びます。名前が似ているので、起動したい版を指定する場合は起動コマンドの末尾に `--game StarRelayRaw`、`--game StarRelay`、`--game StarRelayGear` のいずれかを付けます。

| 環境 | 再ビルド | 起動 |
|---|---|---|
| macOS・Linux | `cmake --build --preset debug-run` | `./build/ninja-debug/GameApp` |
| Windows | `.\tools\Scripts\build-windows.cmd` | `.\build\ninja\Debug\GameApp.exe` |

以降もリポジトリ直下で実行します。Xcode では作品を選んだ後、共有 Scheme でもう一度実行します。ToyKit 版の単独ビルド用に作った `build/relay-clean` には他の2作品が入りません。

### 変更前に確かめること

画面の星の数は **0 / 8** です。左が拾った数、右が必要な数です。このようにゲーム画面に重ねて表示する情報を **HUD** と呼びます。

| 操作 | キーボードの初期設定 | ゲームパッド |
|---|---|---|
| Toby を動かす | 矢印キー | 左スティック |
| 磁石で星を引き寄せる | V | North（上） |
| ジャンプする／師匠に渡す | Z | Confirm |
| ポーズする | Enter | Start |

移動するか磁石を使うと、25 秒のカウントダウンが始まります。トゲに当たると残り時間が 3 秒減ります。星を8個集めると中央に師匠が現れます。近づいて受け渡しの案内が出たら、決定ボタン を押してクリアです。

## 星を1個だけ動かす

最初の星を、広場の端から中央寄りに動かします。地面の左右が X、奥行きが Z、高さが Y です。今回は **X だけを −13 から 0 に**変えます。

| 版 | 探すもの | 変更後 |
|---|---|---|
| Raw | [配置表](../../Game/StarRelayRaw/GameApp.cpp)の最初の `Vector2(-13, 7)` | `Vector2(0, 7)` |
| ToyKit | [MakeRunLayout](../../Game/StarRelay/Scenes/RunScene.cpp) の `star("Star01", -13, 7)` | `star("Star01", 0, 7)` |
| Gear | [Layout.json](../../Game/StarRelayGear/KitGear/Scenes/Run/Layout.json) の `Star01` | `"position": [0, 0, 7]` |

**Raw と ToyKit** はファイルを保存し、上の表のコマンドで再ビルドします。両方を編集してからまとめてビルドしても構いません。

**Gear** は開発者モードで起動し、**F10 → Layout** で `Star01` を選びます。X を 0 にして **Save and restart** で反映します。エディターの代わりに JSON を直接編集する場合は、ゲームを終了してから保存し、起動し直します。JSON は名前と値の組を記録するテキストファイルです。

**確認**　以前の場所から星が消え、中央寄りに1個あります。合計は **0 / 8** のままです。Raw の2番目の数値は Z です。Gear の配列は X、Y、Z の順なので、同じ 7 が3番目に入ります。

## 9個目の星を追加する

新しい星を X = −12、Z = −5 に置きます。ここでは「位置を追加すると、必要な個数は何をもとに決まるか」に注目します。

### Raw では配置と必要数をそろえる

[GameApp.cpp](../../Game/StarRelayRaw/GameApp.cpp) の `locations` で末尾の要素の後にカンマを付け、`Vector2(-12, -5)` を追加します。次に [Round.h](../../Game/StarRelayRaw/Round.h) の `StarCount` を 8 から 9 に変更して再ビルドします。

`Reset` の `static_assert` は、配置表の長さと `StarCount` をビルド時に比較します。ここでエラーが出たら、両方が 9 になっているか確認してください。

### ToyKit では配置から数える

[RunScene.cpp](../../Game/StarRelay/Scenes/RunScene.cpp) の `layout.markers` で `Star08` の後にカンマを付け、`star("Star09", -12, -5)` を追加して再ビルドします。マーカーは物を置く場所を示す目印です。

同じファイルの `DefineWorld` を見ると、`Stars` に属するマーカーの数を `MakeRunPhases` に渡しています。これが必要な回収数です。

### Gear ではマーカーを追加する

[Gear 版の実習](../../Game/StarRelayGear/README.md#9個目の星を追加する) に沿って F10 の Layout から追加できます。以下はそのとき保存される値と、直接ファイルを編集する場合の手順です。

[Layout.json](../../Game/StarRelayGear/KitGear/Scenes/Run/Layout.json) の `markers` 配列で、`Star08` の要素を複製し、複製した方の `id` と `position` を次の値にします。前後の要素とはカンマで区切ります。

```json
{
  "group": "Stars",
  "id": "Star09",
  "position": [-12, 0, -5],
  "wait": 0.0,
  "yaw": 0.0
}
```

`id` は個々の目印を区別する名前、`group` は仲間をまとめる名前です。`id` は重複を避け、`group` は他の星と同じ `Stars` にします。保存してゲームを起動し直します。

### 8個目と9個目を見比べる

3版とも開始時は **0 / 9**、**8 / 9** では師匠がまだいません。**9 / 9** になったら中央に師匠が現れます。師匠が現れることと、星を渡してクリアすることは別の処理です。

| 版 | 最後の星を拾ってから師匠が現れるまで |
|---|---|
| Raw | [UpdateStars](../../Game/StarRelayRaw/GameApp.cpp) が回収数を増やし、`AllStarsCollected()` が成立したら `SpawnMaster()` を呼びます。 |
| ToyKit | [UpdateStars](../../Game/StarRelay/Scenes/RelayScene.h) が星を拾うたびに `Item.Collected` を送ります。[MakeRunPhases](../../Game/StarRelay/Scenes/RunScene.cpp) で指定した回数に達すると配達に進みます。 |
| Gear | [UpdateStars](../../Game/StarRelayGear/Scenes/RunScene.h) が最後の1個で全回収を通知します。[Phases.json](../../Game/StarRelayGear/KitGear/Scenes/Run/Phases.json) が `StarRelayGear.AllStarsCollected` を受けて配達に進みます。 |

ToyKit と Gear では、星集めを `Collect`、配達を `Deliver` と呼びます。こうしたゲームの進行段階が **フェーズ** です。両版とも `Deliver` に入ると `Master` が `Present`（登場）になります。

**元に戻すとき**は追加した星を削除し、Raw の `StarCount` を 8 に、最初の星の X を −13 に戻します。C++ の変更を再ビルドし、開始時に **0 / 8** と表示されることを確かめます。

## 次の実験　磁石の待ち時間を短くする

V または上のフェイスボタンを押すと、磁石と無敵は 1.5 秒続き、発動から 5 秒でゲージが満タンになります。効果はそのままで、再使用までを 3 秒にするには、どこを変えるでしょうか。

- **Raw** では [Round.h](../../Game/StarRelayRaw/Round.h) の `PulseCooldownSec` を `5.f` から `3.f` に変えます。[Activate](../../Game/StarRelayRaw/Round.h) で、効果の残り時間 `pulse` と再使用までの時間 `cooldown` を別々に設定しています。
- **ToyKit** は [RelayScene.h](../../Game/StarRelay/Scenes/RelayScene.h) の `PulseCooldownSec` を `3.f` にします。入力から発動までの流れは [CourierBehavior](../../Game/StarRelay/Scenes/Delivery.cpp) → [MakeToby](../../Game/StarRelay/Scenes/RunScene.cpp) → `ConfigureRuntime` の順です。
- **Gear** は [RunScene.h](../../Game/StarRelayGear/Scenes/RunScene.h) の `PulseCooldownSec` を `3.f` にします。設定は作品ごとに独立しているため、変更した版だけ再使用までの時間が短くなります。

Gear 版で [Courier.lua](../../Game/StarRelayGear/KitGear/Scripts/Behaviors/Courier.lua) を開くと、North を押したときに `StarRelayGear.Magnet` を要求しています。[Toby の ApplyEffect](../../Game/StarRelayGear/KitGear/Characters/Toby.json) から呼ばれる `StarRelay.Pulse` が、実際に使えるか判断します。ボタンを押したときの処理を調べたいときは Lua、待ち時間を調べたいときはGear 版の RunScene.h を開きます。

ゲージが 3 秒で満タンになり、星を引き寄せる効果は約 1.5 秒で切れたら成功です。元の遊び方に戻すには変更した作品の `PulseCooldownSec` を `5.f` に戻して再ビルドします。

## 困ったとき

| 症状 | 確認すること |
|---|---|
| 作品が一覧で「次回追加」のまま | [作品選択](../setup/launcher.md)を済ませ、再ビルドした実行ファイルを開いたか確認します。 |
| F10 で配置を編集できない | 起動した作品が `StarRelayGear` か、[開発者モード](../reference/toylib/12-engine-developer.md)が有効かを確認します。 |
| Gear で保存した変更が消えた | `build` 内で起動するとコピー側を編集します。再ビルドで上書きされる前に変更を控え、リポジトリ直下から起動して反映します。 |
| 星が増えない | Gear の `group` が `Stars` か、`id` が重複していないかを確認します。C++ 版では再ビルド先も確認します。 |

次は [Raw でジャンプの高さを変える](../toylib/world.md)・[ToyKit で師匠の行動を変える](../../Game/StarRelay/README.md#師匠の出迎えを試す)・[Gear で巡回を試す](../../Game/StarRelayGear/README.md#師匠を巡回させる) のどれかに進んでください。
