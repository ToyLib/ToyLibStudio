# AssetManager 設計整理

main の 49df6a07 から codex/asset-manager で実施。計画を先に記録し、各段階で検証してコミットする。

## 方針

ゲームからの Mount 定数、取得 API、shared_ptr による共有、同期ロードを維持する。AssetManager が窓口となり、パス解決、型別の識別とキャッシュ、組み込み画像生成、診断の責務を分ける。外部の参照を強制的に切らず、GPU 側の解放は既存の Renderer の仕組みに任せる。

## Phase 0　現状と比較基準

取得経路と参照元、Studio の切り替え、終了順序を確認する。Mesh の座標系指定を変えた再取得を再現し、GL・VK の描画と既存テストの基準を記録する。

## Phase 1　マウントとパス

AssetMountTable に登録・解除、ディレクトリ変換、論理パスの分解を移す。未登録名、絶対パス、Assets の解除、同一設定の再登録、設定変更時の無効化、表記の揺れを検査する。明示マウントと旧来の論理パスの区別を保つ。

## Phase 2　キャッシュ

AssetCache で検索、成功時の登録、失敗時の再試行、マウント別消去を統一する。識別にはマウントと相対パスに加え、Mesh の座標系、フォントサイズ、画像の由来を使う。座標系の回帰テストを正しい挙動に更新する。

## Phase 3　寿命

組み込み画像の生成を BuiltinTextures に分離する。CollectUnused でキャッシュ単独所有のものを明示的に回収し、Mesh が保持する画像も考慮する。参照中の保持、再取得、終了時の解放を検証する。自動回収は行わない。

## Phase 4　診断と統合

F3 に種類別件数、ヒット、ミス、失敗、単独所有数を表示する。Studio のマウント切り替え、CTest、CMake と Xcode の両対応・VK 専用ビルド、GL・VK の描画と解放を確認し利用手順を記録する。

非同期化、ストリーミング、ホットリロード、ハンドル化、配布形式、メモリ予算は別途検討する。

### Phase 0 実施記録

GltfVertices で座標系指定を変えても同一インスタンスが返ることを再現。CTest 22/22。M4 Pro で MaterialBlend の GL・VK 全画素一致（不透明背景 255、透明背景 0/128/255）。Studio の3種の Designer は Assets のみを明示解放する。終了時は GPU 待機、ゲームと UI の終了、キャッシュ解放、OpenAL と Renderer の停止の順。Mesh → Material → Texture と BGM は共有参照を使う。単発 SE と SoundComponent は OpenAL にバッファ番号のみ渡しているため、回収導入時にソース側も参照を保持する。

### Phase 1 実施記録

AssetMountTable へ分離し、既存の型名は別名として維持。区切り文字、重複スラッシュ、単独のドットを揃え、親参照は変換先の意味を保つため残す。設定変更時の再取得と同一設定の保持を含む Gltf・StudioConfig・Render が成功。

### Phase 2 実施記録

5種類のキャッシュに同一の取得・消去規則を適用。Mesh の左右差、同一条件での再利用、フォントサイズ、画像の由来、ロード失敗後の再試行を含む Gltf・StudioConfig・Render が成功。

### Phase 3 実施記録

BuiltinTextures に生成処理を移し、CollectUnused は Mesh、Texture の順でキャッシュの単独所有分を回収する。Mesh は共有頂点配列の強制解放をやめ、SE は OpenAL ソースが使用中の共有参照を保持し最終解放時にバッファを破棄する。Gltf・Render と MaterialSmoke GL/VK（TOY_TEST_AUDIO_LIFETIME=1、音量ゼロ）成功。停止後のバッファ解放、単発 SE のマウント解放時の保持、組み込み画像の回収を確認。

### Phase 4 実施記録

[利用手順](../../reference/toylib/03-asset.md) を更新。F3 の Assets を展開中だけ、他の統計と同じ 0.25 秒間隔で単独所有数を走査する。検証用の OverlaySmoke と DebugMonitor のコピーでパネルを展開し、白画像を 2 回取得した後、GL と VK の表示用データが保持 1、単独所有 1、ヒット 1、ミス 1 になることを確認した。

M4 Pro / macOS の Debug で CMake・Xcode の GL＋VK と VK 専用ビルドが成功。CMake の CTest は両構成とも 22/22。StudioConfigTests では StudioPaths::Mount で同名モデルを持つ別作品に切り替え、保持中の旧モデルと別のインスタンスを取得。MaterialSmoke、OverlaySmoke、PointComputeSmoke、FirstLightSmoke の 3 経路と UploadSmoke の VK 2 構成の計 14 実行が成功。Vulkan 同期検証のエラー、終了時の回収残件ともになし。MaterialBlend は不透明・透明の両背景で GL と VK の全画素一致。Windows・Linux と Release は今回の実機検証対象外。

## Phase 4 完了後の計画

Phase 4 の後にデバッグ表示を分割した。現在は F3 が画面内のパフォーマンス表示、F7 が Debug Monitor で、キャッシュ統計は F7 の Assets タブで確認できる。

### 優先度 高　ロード処理とリソース本体の責務分離

ゲーム側の取得 API、同期ロード、キャッシュの共有規則を維持し、次の順で進める。

1. Texture を先行例に、ファイルや埋め込みデータから画像をデコードする処理と、GPU リソースを生成する処理を分ける。パス解決には AssetMountTable を使い、GPU 転送は [Renderer の既存の仕組み](gpu-resource-uploads.md) に接続する。
2. Mesh が Material と Texture を取得する経路を整理する。外部画像と埋め込み画像の識別、依存先の共有、読み込み失敗時の再試行を確認する。
3. 画像とモデルで得た知見をもとに、音声とフォントでも読み込みとリソース生成を分ける利点を評価する。

GL・VK で描画結果を比較し、キャッシュの再利用、参照中のリソースの保持、未使用分の回収、Studio の作品切り替えに回帰がないことを確認して一区切りとする。

### その後の検討候補

| 優先度 | 項目 | 検討内容 |
|---|---|---|
| 中 | メモリ使用量 | F7 の Assets に CPU・GPU 別の推定使用量を表示する。共有分の二重計上を避け、推定できない項目を明示する。 |
| 中 | 未使用リソースの回収 | シーン遷移時などに CollectUnused を呼ぶ効果と処理時間を測り、自動回収の要否を判断する。 |
| 中 | ホットリロード | Studio で変更した画像やモデルを再読み込みし、失敗時には直前の表示を維持する。 |
| 低 | 非同期ロード | ロード待ちが問題になる作品で、CPU 側の読み込みとデコードをバックグラウンドに移す。 |
| 低 | パッケージ化 | 独立アプリの配布時にも、ゲーム側のマウント名と相対パスを維持できる形式を検討する。 |

エンジン全体の次の見直し候補は AudioSystem、InputSystem、Actor・Component の寿命管理、Physics・Collision、シーン管理と遷移。着手順は未定。
