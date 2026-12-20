# Scene Marker 実装メモ

シーン内で ID を付けた地点を共有する。開発モードで F10 → Layout → + Marker を選択する。選択中の配置または原点から開始し、Marker ID、XYZ、Yaw を編集する。Save JSON + restart で保存すると、シーン再読み込み後にゲームから ID で取得できる。

## 1. 配置データと参照

`Layout.json` に省略可能な `markers` 配列を追加する。

```json
{
  "markers": [
    { "id": "OpeningEye", "position": [5, -0.419219, -1.75] },
    { "id": "OpeningTarget", "position": [-2, -2.419219, -2.75] }
  ]
}
```

- ToyKit の `SceneLayoutDesc` に `SceneMarker` の配列を持たせる。位置はワールド座標。向きは既存の配置と同じ度数の `yaw` を任意指定し、省略時は 0 度とする。
- ID はシーン内で一意とする。空白だけの ID、重複、不正な座標は `ParseScene` で検出し、保存時にも同じ検証を使う。
- `IScene::FindMarker(id)` は未配置なら `nullptr` を返す。レイアウト再読み込みをまたいで戻り値を保持しない。実行用 Actor は生成しない。

### グループと往復経路（P9）

`group` と `route` は省略できる。グループは文字列の完全一致で判定する。経路は始点に定義し、`to` に同じシーン内の別のマーカー ID を指定する。終点を改名・削除した場合は保存前に **Route to** を選び直すか **(None)** で解除する。

```json
{
  "markers": [
    { "id": "Pickup", "group": "Stars", "position": [1, 0, 2] },
    { "id": "West", "group": "Spikes", "position": [-5, 0, 0],
      "route": { "to": "East", "period": 6, "phase": 0 } },
    { "id": "East", "position": [5, 0, 0] }
  ]
}
```

`period` は正の往復秒数（既定 6）、`phase` は開始位相（度、既定 0）。ToyKit が保存時・読み込み時に参照先と数値を検証する。移動方法はゲーム側で決める。[Star Relay](../../../Game/StarRelay/Scenes/RunScene.cpp) では `Markers().Routes("Spikes")` から始点・終点・周期・位相を取得し、正弦波で往復させる。

### NPC のグループ巡回

Studio で扱うのは ToyKit の配置データまで。F10 → Layout で 2 個以上のマーカーに同じ **Group** を指定し、NPC の **Patrol group** から選ぶ。**Patrol speed** は毎秒の移動距離（既定 2）、各地点の **Patrol wait (s)** は到着後の待機秒数。**Save JSON + restart** で反映する。

```json
{
  "npcs": [
    { "type": "Master", "position": [0, 0, 0], "patrolGroup": "Town", "patrolSpeed": 2 }
  ],
  "markers": [
    { "id": "Gate", "group": "Town", "position": [4, 0, 0], "wait": 1 },
    { "id": "Inn", "group": "Town", "position": [4, 0, 3] },
    { "id": "Well", "group": "Town", "position": [0, 0, 3] }
  ]
}
```

自動生成 NPC は配置位置から Gate → Inn → Well → Gate の順に巡回する。順序は Layout の配列順。マーカーの `route` は不要。**(None)** に戻すと通常の NPC 行動を使う。独自の `RegisterNPC` は引き続きゲーム側の生成処理を優先する。

[PatrolBehavior](../../../ToyKit/include/KitBehavior/PatrolBehavior.h) は移動関数に目的地を渡し、到着が返るまで維持する。標準の Character は `WalkToward` で XZ 平面を歩き、壁の手前で止まる。迂回経路の探索は行わないため、連続する地点同士を歩いて行ける位置に置く。独自の本体では移動関数を差し替えられる。

## 2. Scene Designer での配置と保存

- `LayoutDraft` に Markers グループを追加する。追加時に重複しない仮 ID を付け、ID 編集、移動、向きの変更、削除に対応する。キャラクターの種類やモデルの選択は不要。
- `SceneViewer` の編集画面に地点と ID、向きを表示する。カメラ用に地面から離れた高さにも置けるようにする。
- `LayoutDraft::Serialize` で `markers` に書き戻す。既存の `SaveSceneLayout` による外部変更検出とバックアップを維持する。
- `StudioTests` で旧データ、入力エラー、追加・変更・削除と再読み込み、他の配置データの保持を確認する。編集画面でも空中の地点を保存し、再読み込みで位置が戻ることを確認する。

## 3. Prologue で利用を確認

冒頭の固定カメラで撮影位置と注視点を別々の Marker から取得する。地形に合わせて配置した二人の中点は (-2, -3.419219, -2.75)。この実測値と従来のカメラのオフセットから初期値を設定した。どちらかが欠けた場合や二点が重なる場合は二人の中点から計算する。タイトルから会話を経て草原まで進め、視点の復帰を確認する。

イベントの半径や発火条件は今後 EventTrigger 側で扱う。カメラの画角や補間、キャラクターへの追従も別途検討する。
