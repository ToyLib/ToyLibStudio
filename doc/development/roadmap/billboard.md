# Billboard の照明対応と TextBillboard の互換性

最初の対象は OniTaiji の `FieldSceneBase::PlaceTree`。木の PNG が周囲の明るさや霧になじみ、同じ画面の名前・HP・セリフは従来どおり読めることを目標にする。

## 実装と検証の記録

- 2026-12-17 に画像の SimpleLit、霧、AlphaMask を実装し、OniTaiji の木で有効化した。SimpleLit は既存の色乗算を利用し、CPU で環境光と平行光から色を計算する。
- 既存の型変換と `GetComponent<BillboardComponent>()` を維持するため継承は変更せず、描画行列だけを共有した。画像の描画による Actor の回転更新を廃止した。
- 実フォントとレンダラーが必要な検査は `StarRelayRawSmoke`、Vulkan のパイプライン選択は `RenderTests` に追加した。
- 一時的に StarRelayRaw に木と HP 文字を配置し、OpenGL と Vulkan で昼、夕、夜、霧を確認した。木の背後のキャラクターが葉で隠れ、透明部分では見える。文字の色は変化しない。通常シーンの変更前後で OpenGL の比較フレームは一致した。Vulkan は中央のキャラクター付近に差があり、完全一致は確認できていない。
- 未チェックの項目には手動での追加確認が残る。とくに CharacterDesigner のプレビュー、ゲーム内の会話と木の衝突範囲を確認する。

## 描画の役割

| コンポーネント | 用途 | 姿勢と描画 |
| --- | --- | --- |
| SpriteComponent | HUD、画面上の画像 | UI パス、深度テストなし |
| BillboardComponent | 木、草、遠景などの平面 | World パス、カメラに追従。照明は画像ごとに選択 |
| TextBillboardComponent | 名前、HP、セリフ | World パス、ScreenAligned、Unlit、距離フェード |
| MeshComponent | 立体モデル | Actor の姿勢とモデルの法線を使って陰影を付ける |

## 1. 変更前の挙動を記録する

- [ ] OpenGL と Vulkan それぞれで、同じカメラ・光源・解像度の比較画像を残す。StarRelayRaw のラベル、CharacterDesigner のプレビュー、ToyKit の名前とセリフを確認する。
- [ ] 名前は別 Actor、セリフはキャラクター本体に付く。カメラを周回・俯瞰させて、文字の向き、サイズ、重なり、キャラクター本体の回転を記録する。
- [ ] 距離フェードは最大距離を D、幅を W（0 < W < D）として、D−W で不透明、D−W/2 で半透明、D 以上で描画なしを確認する。ポーズ中のシーン設定変更、HP 更新、空文字からの復帰も確認する。
- [x] `tests/Smoke/StarRelayRawSmoke.cpp` と `tests/ToyLib/RenderTests.cpp` で、行列・フェード計算と描画状態のうち自動で検証できる範囲をテストにする。

## 2. 姿勢計算を切り出し、継承を整理する

当初の候補は `VisualComponent → BillboardBaseComponent` の下に画像と文字を兄弟クラスとして置く構成。基底は位置、カメラ、テクスチャ寸法、Scale から描画行列を作る。文字のテクスチャ更新、距離フェード、描画キューへの登録は文字側に残す。

- [x] 先に現行の継承関係で行列計算だけを共通化する。カメラが真上にある場合のフォールバックと、テクスチャ寸法 × コンポーネント Scale × Actor Scale を維持する。
- [ ] 通常の Billboard が描画中に行う `owner->SetRotation()` は別変更で外す。木の薄い Collider がカメラに追従しなくなるため、配置時の回転と衝突範囲を実機で確認する。文字側にはこの副作用を持ち込まない。
- [x] 兄弟化すると `BillboardComponent*` への暗黙変換と、`dynamic_cast` を使う `GetComponent<BillboardComponent>()` での文字取得が失われる。利用箇所と公開 API の互換性を確認し、互換性が必要なら現行継承と共通関数を維持する。
- [x] 文字の既定値は UnlitQuad、深度テストあり、深度書き込みなし、Alpha、両面描画を維持する。レイヤー、描画順、文字色も変更前と比較する。`SetYawOnly(false)` の有効化は第5段階で行う。

第1段階の比較で文字に差が出た場合は、この段階で解消してから照明に進む。

## 3. 画像だけに照明と霧を追加する

- [x] 既定は従来の Unlit、霧なし。木だけ明示的に SimpleLit と霧を有効にする。共有の UnlitQuad を使う文字、足元マーカー、UnlitMesh の既定動作を保つ。
- [x] GL / VK でシーンの環境光と平行光を参照する。木は上向きの仮想法線で拡散光を試す。板の回転を照明計算から切り離し、光源を固定してカメラを周回しても木の明るさが変わらないことを確認する。
- [x] 昼・夕・夜と霧の有無を切り替え、隣の Mesh と木の色調、文字の可読性を比較する。点光源は木の中心での距離減衰を次の検証候補とする。

## 4. 木の透過と奥行きを検証する

- [x] 通常の AlphaBlend を既定に保ち、木には任意で AlphaMask を指定できるようにする。閾値未満の画素を破棄し、残った画素は深度を書き込む。
- [ ] 木を前後に重ね、透明部分から奥の木が見えること、幹の背後ではキャラクターと名前が隠れること、輪郭が粗くなりすぎないことを両バックエンドで確認する。
- [x] 採用した API と互換性の注意点を [Graphics リファレンス](../../reference/toylib/05-graphics.md) に反映する。

## 5. 画像と文字の向きを選択する

- 画像は `YAxis` を維持し、文字の既定は `ScreenAligned` に変更する。逆ビュー行列の回転軸を使い、カメラ位置の移動を文字の位置に加えない。
- `CameraFacing` はカメラ位置に正対する。真上・真下ではカメラ軸を使い、視点と同じ位置では画面に合わせる。
- `StarRelayRawSmoke` で俯瞰、ロール、真上、視点と同位置、モード切り替え、距離フェードを検査する。

## 6〜9. Object Designer と Layout

画像の Pivot、ObjectDesc の texture と billboard、Object Designer の New → Texture、Layout からの配置に対応した。OniTaiji の PlaceTree は Object/Tree に移行した。旧 Layout を手動で持ち込む場合は type の Tree を Object/Tree に変更する。

## 10. Object Designer の簡易影

`simpleShadow` は常に保存し、新規作成時は無効。Object/Tree は有効にした。旧 ShadowSpriteComponent（削除直前の f64ca502）で使われていた円形テクスチャ生成を共有し、描画には現行の GroundConformSpriteComponent と UnlitQuad を使う。影の頂点は地面から 0.025 上げる。GameplaySmoke で別の床の下にある斜面への追従と、配置倍率変更、非表示を確認する。

## 11. Directional Shadow

`simpleShadow.mode` に Contact または Directional を保存する。新規作成時は Contact。OniTaiji の Object/Tree は Directional、maxStretch は 3。太陽の高度と平行光の方向に応じて地形のサンプル位置を変え、根元と光源側の半径を維持する。影の頂点配列は向きと伸び率の変化が一定量を超えたときに再構築する。Vulkan ではフレームのフェンスが完了するまで使用した頂点配列を保持する。
