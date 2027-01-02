# Material・Shader の設計整理

起点は main の `1d49720e`。作業ブランチは `codex/material-shader-design`。[パス別リソース分離](render-pass-resources.md)に続く計画。計画書を先にコミットし、各 Phase を個別に検証・コミットする。

## 目的と対象

Mesh と SkinnedMesh について、共有する材質、描画ごとの上書き、シェーダーの選択、GPU への転送を分ける。同じ Material を通常描画、輪郭、Capture で使い回しても描画順で色が変わらず、GL と VK で同じ材質の意図を表現できることを目標とする。

- [Material](../../../ToyLib/include/Asset/Material/Material.h) はテクスチャと材質値を持つ。GL 有効時には GLShader を引数に取る BindToShader も公開する。[GL の描画処理](../../../ToyLib/src/Render/GL/DrawDispatch.cpp)は一時色を Material に書き込み、元の指定を保存せず解除している。
- [VK の描画処理](../../../ToyLib/src/Render/VK/VKRenderer_Draw.cpp)は Mesh と SkinnedMesh で基底色、光沢、テクスチャ利用を別々に決定する。両方とも Payload の上書きを読むが、Material 自身の上書きは参照していない。単色時のテクスチャ処理にも差がある。
- [SkeletalMeshComponent](../../../ToyLib/src/Graphics/Mesh/SkeletalMeshComponent.cpp) は通常描画で Skinned を要求する。[VKPipelineResolver](../../../ToyLib/src/Render/VK/Pipeline/VKPipelineResolver.cpp) は描画時に SkinnedMesh 系を選び直す。キューに入れるハンドルと実際の描画で別々に名前が決まるため、ソートへの影響を確認する。

## 責務と優先順位

| 担当（新設名は仮） | 責務 |
| --- | --- |
| Material | 共有する色、光沢、DiffuseMap の所有とテクスチャ使用設定。既存の編集 API を維持する |
| MeshPayload・SkinnedMeshPayload | その描画だけの色、Toon、地面用パラメータ、透明度。変換行列とボーンは既存の経路に残す |
| ResolvedMeshMaterial | 描画直前に読み取り専用の入力から作る値。GPU ハンドルを保持せず、テクスチャの借用は描画呼び出し内に限定する |
| GL・VK の転送処理 | GL の Uniform・テクスチャ単位、VK の Push Constants・Descriptor に変換する。白テクスチャなどの代替資源は各バックエンドで管理する |
| シェーダー選択 | 種類・パス・描画状態から用途を決め、GL のプログラム名と VK の Pipeline 名への対応を各バックエンドで管理する |

色指定の優先順位案は **描画ごとの上書き → Material の上書き → 通常の材質**。単色指定中はテクスチャを色計算に使わない。通常時は使用指定と DiffuseMap の両方が必要。テクスチャ欠落と Material 欠落を区別する。既存のアルファ、マスク、影への影響は Phase 0 で確認し、意図した修正と既存動作の維持をテストで区別する。

## Phase 0　現状の固定と差分の把握

- Mesh・SkinnedMesh の収集から描画までを追い、Material、RenderItem.texture、Payload、シェーダー内の分岐を対照表にする。通常・輪郭・Capture・Shadow で使用する名前、ソートキー、代替処理も記録する。
- 同一 Material を通常 → 輪郭 → 通常の順で描く小さな検証シーンを用意する。永続色指定、テクスチャなし、使用 OFF、半透明のスキン、材質なしを含める。GL と VK で個別に基準を採り、現状の差を記録する。
- Field 3 枚と First Light 7 枚、描画回数、RenderTests を再確認する。基準比較では入力と更新・描画フレームの対応を記録し、前回の一時的な画像差を追跡できるようにする。

完了条件は、意図的に直す差と維持する値を各バックエンドで特定できること。現状の不具合を恒久的な期待値にしない。

## Phase 1　材質値の共通化

- 描画 API に依存しない値型と解決関数を追加する。入力は const Material と描画ごとの値に絞る。既存の Mesh と SkinnedMesh の Payload は小さな変換処理で接続する。
- 基底色、単色指定、テクスチャ利用、SpecPower、Toon、Opacity、地面用の値を検証する。Ambient・Specular 色など現在読み出されていない設定の有効化は別途扱う。
- RenderTests に上書きの組合せ、同じ材質を繰り返し解決した場合、欠落時の既定値を追加する。

完了条件は GPU なしで優先順位を検証でき、解決前後で共有 Material の値とテクスチャ所有権が変化しないこと。

## Phase 2　GL・VK の転送処理を移行

- GL の Mesh・SkinnedMesh は共通の値から Uniform を設定し、描画中の SetOverrideColor を除去する。材質なしでも直前の Uniform が残らないようにする。公開済みの BindToShader は互換用に同じ GL 転送処理へ委譲する。
- VK は VKMeshPC などへの詰め替えとベースマップ選択をまとめる。既存のレイアウト、白テクスチャ、影、ボーンの Set 番号と寿命管理を維持する。
- 先に GL、次に VK を切り替えて同じ検証シーンを比較する。描画順を逆にした場合や Capture を挟んだ場合も確認する。

完了条件は通常描画が一致し、永続指定の消失とバックエンド間の上書き差が解消すること。意図した修正は対象ケースと理由を記録し、差分を基準画像の一括更新で吸収しない。

## Phase 3　組み込みシェーダーの選択を整理

- Mesh・SkinnedMesh の通常・影の用途を型で表し、名前の対応を集約する。既存の文字列 API とゲーム側の名称を維持する。GL の動的な描画状態と VK の事前生成したバリエーションはそれぞれの実装に残す。
- VKPipelineResolver と登録処理の対応をテストする。CW・CCW、カリング、Alpha・Additive、深度書き込み、Shadow の分岐と SkinnedMesh の代替条件を確認する。未対応の組合せを暗黙に追加しない。
- キュー収集時と描画時の選択を照合し、ソートに用いる識別子と実際のバリエーションの関係を明確にする。再作成前の Pipeline ポインタをキャッシュしない。透明描画の順番を維持する。

完了条件は対象の組み込み用途に未登録の参照がなく、リサイズ・VSync 変更後も有効なシェーダーを選択できること。

## Phase 4　回帰検証と利用方法の文書化

- 旧分岐を整理し、材質の設定例、上書きの優先順位、GL・VK の対応表、組み込み用途を追加するときの変更箇所を開発ドキュメントに残す。
- CMake Debug と Xcode Debug を両対応・VK 専用の両構成でビルドする。CTest は両構成で実行し、両対応版 GL・VK と専用版 VK で OverlaySmoke、PointComputeSmoke、FirstLightSmoke と材質検証シーンを確認する。
- Release で GraphicsBaseline.py と PushBaseline.py を実行する。Field の描画回数 441・443・279、各 RTT 14、基準画像 10 枚、Vulkan 同期エラーなし、終了時の回収保留ゼロを確認する。実測環境と未検証の環境を明記する。

## 今回の範囲外

ゲーム独自の描画シェーダー登録、Shader Reflection、PBR 化、Render Graph、Compute・Particle の再設計、GL のバージョン変更、保留中の性能調査は別計画とする。今回の整理で得た用途と入出力の対応表を、将来の拡張 API の検討材料にする。

## 実施記録

### Phase 0

| 経路 | GL | VK |
| --- | --- | --- |
| Mesh / SkinnedMesh | Mesh / Skinned。単色を共有材質に書き込んでから解除 | Mesh / SkinnedMesh 系。Payload の単色のみ反映 |
| 色とテクスチャ | DiffuseMap と使用指定を参照。材質なしでは前回の Uniform が残る | 材質なしで白・光沢 64。DiffuseMap を参照 |
| Shadow | ShadowMesh / ShadowSkinned | 同名の専用 Pipeline |
| Capture | World と同じ材質を使用 | World と同じ材質を使用 |

両 MeshPhong.frag は単色時に照明とテクスチャを経由せず霧と透明度を適用する。地面のタイル値と通常テクスチャのアルファを維持する。FrameQueueBuilder の Pipeline キーは影のグループ化に使用される。静的メッシュが RenderItem.texture にも設定するマップは材質の参照元としては使わない。

M4 Pro で RenderTests、Field 3 枚、First Light 7 枚と所定の描画回数を確認。MaterialSmoke の共有材質は輪郭と Capture の後で GL が上書き無効、VK が有効になった。これは CPU 側の状態の観測であり、画素の一致を示すものではない。First Light の比較用ビルドは手動入力を無効化し、更新番号・seed と描画の欠落をログに残す。

### Phase 1〜2

[ResolvedMeshMaterial](../../../ToyLib/include/Render/ResolvedMeshMaterial.h) は描画時の値を返し、Texture は Material からその呼び出し中だけ借りる。Material がなければ白、光沢 64、テクスチャなし。Material があればその既定値を含めてユーザーの指定を使う。GL は BindGLMaterial、VK は PushMeshMaterial に転送を集約した。後続のレンダラー整理で互換用の Material::BindToShader を廃止し、GL への転送は描画側だけで行う。描画側で管理する Toon、地面、透明度は変更しない。

### Phase 3

[MeshShader.h](../../../ToyLib/src/Render/MeshShader.h) で用途を選び、描画状態を設定し終えた RenderItem に対して GetDrawPipeline を呼ぶ。GL の登録名は MeshProgramName に、VK の登録名は [VKMeshPipelineNames.h](../../../ToyLib/src/Render/VK/Pipeline/VKMeshPipelineNames.h) に集約した。VK は同一パスでは解決済みのハンドルを再利用する。影生成などパスが異なる場合や未解決の場合は、実際のパスで描画直前に解決する。キューのハンドルはそのフレーム内だけで使う。従来の GetPipelineHandle も利用可能。

| 用途 | GL | VK |
| --- | --- | --- |
| 静的 | Mesh | Mesh、Mesh_CW、カリングなしなら Mesh_NoCull |
| スキン | Skinned | SkinnedMesh、SkinnedMesh_CW |
| 半透明スキン | Skinned | SkinnedMesh_Alpha、SkinnedMesh_Alpha_CW |
| 加算スキン | Skinned | 深度書き込みなしで SkinnedMesh_Add、それ以外は通常のスキン |
| 影 | ShadowMesh、ShadowSkinned | ShadowMesh、ShadowSkinned |

通常スキンの VK バリエーションが欠けた場合のみ SkinnedMesh を代替にする。影は代替しない。用途追加時は共通の選択、GLRenderer_Shader の登録、VKRenderer_Pipelines の登録と VKPipelineResolver の選択を対で変更し、RenderTests と MaterialSmoke の対応表にも追加する。

## 材質の使い方

```cpp
auto material = std::make_shared<toy::Material>();
material->SetDiffuseMap(texture);
material->SetDiffuseColor(Vector3(0.8f, 0.6f, 0.4f));
material->SetSpecPower(32.0f);
material->SetSpecularStrength(0.5f);
material->SetUseTexture(true);
material->SetOverrideColor(true, Vector3(1, 0, 0));
```

この例では材質を共有する全メッシュが赤になる。輪郭など個別の描画で Payload に色を指定すると、その描画だけ Payload の色を使う。通常の見た目に戻すには `SetOverrideColor(false, Vector3(0, 0, 0))` を呼ぶ。通常メッシュではテクスチャが有効ならその色を使い、無効なら DiffuseColor を使う。地面のタイル描画ではテクスチャと DiffuseColor を乗算する。

`SetSpecPower` はハイライトの鋭さ、`SetSpecularStrength` は強さを指定する。強さの既定値は 1 で、0 なら鏡面反射を消す。`GetSpecularStrength()` で値を取得できる。GL・Vulkan ともに Toon の場合は段階化した後に強さを掛ける。

glTF の `pbrMetallicRoughness` は Phong 用に近似する。`gloss = 1 - roughnessFactor` とし、強さには gloss、鋭さには `1000 × gloss²` を使う。このブロック内で粗さを省略すると 1 として扱う。

### Phase 4 の検証

MaterialSmoke は外部アセットに依存しない。CTest とは別に CMake の MaterialSmoke ターゲットをビルドし、ビルド先で `./MaterialSmoke GL` または `./MaterialSmoke VK` を実行する。通常描画、輪郭、Capture、材質なし、半透明スキン、マップ使用切替と画面再作成を検査する。

M4 Pro の Debug で検証用コピーに読み戻しを追加し、1280×720 のフレーム 3・6・10・14・18 を比較した。上下の向きを合わせた GL と VK の RGB は全画素一致した。各 API 内で描画順変更前後の 3 と 6、マップなしと使用 OFF の 10 と 14 はそれぞれ RGBA 一致。半透明スキン部分の出力アルファは GL が 191、VK が 255 だった。既存のアルファ用ブレンド係数が GL は SRC_ALPHA、VK は ONE のためで、今回の材質整理では変更していない。

CMake Debug と Xcode Debug は GL・VK 両対応版、VK 専用版ともビルド成功。CTest は各 20/20、MaterialSmoke・PointComputeSmoke・OverlaySmoke・FirstLightSmoke は両対応版 GL・VK と専用版 VK の計 12/12 件成功。VK で同期検証エラーなし、終了時の回収保留は全件ゼロ。Release の Field 3 枚と First Light 7 枚は既存基準に一致し、Field は 441・443・279 回、RTT 各 14 回の描画を確認した。Windows・Linux は未検証。

## パイプライン作成時の検査

Vulkan Debug はプリセットと実際の SPIR-V を照合する。検査範囲は [Shader Reflection](shader-reflection.md)、追加・診断の手順は [描画リファレンス](../../reference/toylib/06-render.md) を参照。

## 半透明合成の出力アルファ統一

通常合成の RGB は両 API とも従来のまま。GL のアルファ係数を ONE と ONE_MINUS_SRC_ALPHA に変更し、VK と同じ `Aout = As + Ad × (1 − As)` に揃えた。加算合成は変更していない。RenderSurface がキャプチャ画像のアルファに不透明度を掛け、一部の PostEffect も入力アルファを引き継ぐため、不透明背景の合成後もアルファを 1 に保つ。

M4 Pro の CMake Debug（GL・VK 両対応、Makefiles、compile_commands.json あり）で MaterialSmoke をビルドし、build から `python3 -B ../tests/Smoke/MaterialBlend.py` を実行。検証用コピーだけ背景のアルファを切り替え、フレーム3の1280×720画素を比較した。不透明背景では全画素255、透明背景では背景0・半透明部分128・不透明部分255となり、両条件で RGB とアルファがそれぞれ全画素一致した。
