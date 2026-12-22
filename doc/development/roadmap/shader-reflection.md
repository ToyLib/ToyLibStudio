# Shader Reflection 導入計画

起点は main の `e8bb20c9`。作業ブランチは `codex/shader-reflection`。計画書を先にコミットし、Phase 0〜4 を個別にビルド・検証してコミットする。

## 目的と範囲

シェーダー変更時に、C++ 側の設定漏れを GPU 実行前に特定する。対象は Vulkan の組み込み Graphics・Compute と、選択した Game・Sandbox の Compute。実際の SPIR-V から使用するインターフェースを取り出し、既存のパイプライン記述と照合する。ゲーム側 API、GL、シェーダーの出力、Push Descriptor の採用方針は維持する。

- [CMake](../../../CMakeLists.txt) と Xcode の組み込みシェーダーは glslc で Vulkan 1.4・SPIR-V 1.6 に変換している。作品用には両方が [BuildProjectShaders.cmake](../../../cmake/BuildProjectShaders.cmake) を使う。ソースの正規表現解析や別ビルドの成果物を介さず、対象のバイト列とエントリーポイントを基準にする。
- Debug のパイプライン作成時と GPU 不要のテストで検査する。Release は既定で解析処理と依存を外す。毎フレームの解析、パイプライン設定の自動生成、GLSL の書き換え、ゲーム向け独自描画 API は今回の範囲外。
- 結果は ToyLib 内部の値型にコピーし、解析ライブラリのポインタを保持しない。解析失敗、未対応、互換性エラー、未使用の宣言を区別する。診断にはパイプライン名、相対ファイル名、ステージ、対象位置、シェーダー側の要求と C++ 側の値を含める。

## 照合の基準

| 対象 | 確認する内容 |
|---|---|
| Descriptor | set・binding ごとの種類、配列要素数、必要な stageFlags。複数ステージの要求を統合し、競合も検出する。共有レイアウトの余分な binding や広い可視範囲は許容する |
| Push Constants | ステージごとに必要なバイト範囲が宣言に収まること。オフセット、隙間、末尾のパディングを区別する |
| UBO・SSBO | 対応付けた構造体のメンバー位置、配列・行列の stride、行列の格納方向、実際のバインド範囲。可変長配列の要素数は実行時情報として扱う |
| Vertex Input | location、数値種別、成分数、Vulkan の頂点フォーマット変換規則。組み込み変数を除き、行列・配列による複数 location を考慮する |
| Compute | Storage Buffer、Push Constants、ローカルサイズ。LocalSizeId、既定値と特殊化後の値を区別する |

Push Descriptor の有無、動的オフセット、CPU 側の頂点 stride、実際のバッファ容量や同期方法は C++ 側が管理する。SPIR-V だけで判定できない項目を検証済みにしない。

## Phase 0　棚卸しと比較基準

- [VKPipelinePresets](../../../ToyLib/src/Render/VK/Pipeline/VKPipelinePresets.cpp)、[VKPipeline](../../../ToyLib/src/Render/VK/Pipeline/VKPipeline.cpp)、[VKComputePipeline](../../../ToyLib/src/Render/VK/Pipeline/VKComputePipeline.cpp) から、シェーダーとレイアウトの対応表を作る。遅延生成、共有、未使用、テスト用の区別を付ける。
- SPIRV-Reflect を第一候補に、SPIRV-Cross と依存サイズ、ライセンス、SPIR-V 1.6、LocalSizeId、CMake・Xcode への組み込みを比較する。版を固定し、通常ビルドで外部 CLI やネットワーク取得が不要な方法を選ぶ。
- M4 Pro で Release の Field・First Light の画像と描画回数、Debug の起動・パイプライン作成時間を記録する。GL・VK のスモークテストを採る。

完了条件は採用方式、対象一覧、未対応項目、移行前からある差異が記録されること。

## Phase 1　SPIR-V 解析と診断の共通化

- Debug・テスト用の解析器と内部データ型を導入し、両ビルド方式で有効化条件を揃える。解析対象をエントリーポイント単位に絞り、名前のないバイナリでも識別できるようにする。
- ファイル長、ヘッダー、解析エラーを処理する。検査内容は開発用の明示指定で決定的な順にダンプする。シェーダーモジュールの作成・破棄とは寿命を分ける。
- glslc で小さなテスト用シェーダーを生成し、正常系、空入力、切れたデータ、対象エントリーなし、名前情報なし、配列とブロックを GPU なしで検査する。

完了条件は CTest で解析結果と失敗時の診断を再現でき、Release の通常ビルドが解析器なしで通ること。

## Phase 2　Descriptor・Push Constants・Compute

- [VKPipelineDesc](../../../ToyLib/include/Render/VK/Pipeline/VKPipeline.h) と Compute の既存記述を同じ比較器に渡す。Graphics はステージを統合し、Compute は組み込みと作品用の両経路でレイアウト作成前に検査する。
- 作品用の連番 Storage Buffer、Push Constants の範囲と、実行側が仮定するワークグループ寸法を確認する。Particle の 64 といった固定値は照合対象を明示する。特殊化値が未確定なら推測しない。
- binding 欠落、型違い、要素数不足、ステージ不足、Push Constants の範囲不足、ローカルサイズ違いを故意に作る。既存資産はまず診断のみで走査し、本当の不一致と合法な差を分類する。

完了条件は First Light、Particle、PointCompute と通常の描画経路で診断を確認し、誤検出を除いたうえで Debug の確実な不一致を作成失敗として返せること。

## Phase 3　メモリレイアウトと頂点入力

- [VKShaderTypes](../../../ToyLib/include/Render/VK/VKShaderTypes.h) の Scene、Sky、Overlay、Shadow から順に、標準レイアウト型の sizeof・offsetof と実際のバインド範囲を登録する。ネストしたライト配列、行列、代表的な Push Constants と SSBO まで広げる。
- BuildVertexInput が生成する実際の属性を比較器に渡す。正規化形式、整数属性、インスタンス入力、頂点バッファを使わないパスも検査する。
- メンバー位置、行列・配列 stride、頂点 location と型をずらした負例を作る。C++ 型の情報が渡らない作品用バッファでは検査可能な範囲と未検査の範囲を分ける。

完了条件は異常箇所をメンバーや location まで絞り込め、対応表に検査範囲が明記されること。

## Phase 4　統合・回帰検証と利用手順

- 実行中に作られなかったパイプラインも対象一覧から検査する。作品の選択変更、同名ファイル、インクルード変更、クリーンビルドで古い SPIR-V を参照しないことを確認する。
- CMake Debug と Xcode Debug で GL・VK 両対応版と VK 専用版をビルド。CTest は両構成。MaterialSmoke、PointComputeSmoke、OverlaySmoke、FirstLightSmoke は両対応 GL・VK と専用 VK、UploadSmoke は両構成の VK で実行する。
- Release VK は Field 3 枚、First Light 7 枚、Field の描画回数 441・443・279、RTT 各 14 を照合する。同期検証エラーと終了時回収保留がないことを確認する。Debug の解析回数と起動時間、Release の依存とバイナリサイズを比較する。
- [Material・Shader 設計](material-shader-design.md) と開発者向けリファレンスに、新規シェーダーの追加、検査の実行、エラーの読み方、依存更新と未検証環境を記載する。

完了条件は既存作品の描画結果が維持され、意図した不一致がテストと Debug の両方で検出されること。未対応の型や環境は独立した課題として残す。

## 実施記録

### Phase 0

SDK 1.4.328.1 の SPIRV-Reflect（Apache-2.0、実装約222 KB）を採用。SPIRV-Cross（同ライセンス、core 4 cpp 約252 KB＋ヘッダー）も SPIR-V 1.6 と LocalSizeId を扱える。今回は変換機能を使わず、単一翻訳単位で組み込める Reflect に固定する。特殊化が必要な寸法は未対応として通知する。

| プリセット | SPIR-V の基底名 | 頂点入力 |
|---|---|---|
| Sprite、UnlitQuad、RenderSurface | 同名 | Pos3Uv2（各定義を参照） |
| UnlitWire、Ocean、SkyDome | 同名、SkyDome は WeatherDome | Pos3 |
| Mesh、SkinnedMesh | 各 vert と共通 MeshPhong.frag | Pos3Nrm3Uv2、後者は骨と重み付き |
| ShadowMesh、ShadowSkinnedMesh | Shadow_Mesh、Shadow_SkinnedMesh | Pos3、後者は骨と重み付き |
| WeatherOverlay、WeatherOverlayAdd、Fade、PostEffect | 前二者は WeatherScreen 共用、後者は同名 | Pos2 |
| Particle、PointCloud | 同名 | インスタンス、点群 |
| ParticleUpdate | 同名 comp | 固定64 |
| 遅延作成する作品 Compute | FirstLight/Galaxy、Sandbox の PhotonDrift/Drift、試験専用 PointStep | Storage、作品別定数 |

組み込みは全30モジュール。StarField.glsl は include。Scene は短い先頭部分だけを宣言するシェーダーがあり、名前とブロック全長の一致は要求しない。

M4 Pro で MaterialSmoke GL/VK 成功。Debug 計測版の作成32回合計119.831 ms、ウィンドウ作成成功から VK 初期化完了150 ms（通常版165 ms）。Release GameApp 5,592,184 bytes。Field・First Light の全10枚と上記描画回数が既存基準に一致。

### Phase 1

SPIRV-Reflect ef913b3a を同梱。main の入出力のうち検査対象を値にコピーし、モジュールを即時解放する。Debug CMake の ShaderReflectionTests で最適化済みの無名 PointStep、配列 stride、Push Constants、空・端数・不正ヘッダー・main 欠落を確認した。Release のリンク確認は最終検証で行う。

### Phase 2

Graphics 各ステージを同一のセット定義に照合し、型競合は一致しない側で失敗させる。未使用分は許容。Push はメンバーごとに範囲を検査。PointCompute と Particle は実行側と同じ 64×1×1、直接グループ数を渡す汎用 Compute は固定値を仮定しない。全プリセットと PointStep・Galaxy の検査、欠落・型・配列数・可視性・範囲・寸法の負例が成功。Debug VK の MaterialSmoke、PointComputeSmoke（ParticleUpdate 含む）、FirstLightSmoke は同期検証付きで成功。

### Phase 3

| 対象 | 検査範囲 |
|---|---|
| Scene（set 0） | sizeof(VKSceneUBO) 内の宣言済み先頭部分、PointLight 16 個の stride と子要素。WeatherDome のカウント＋パディングは16バイト一括 |
| Shadow（set 0）、Sky・Overlay（set 1） | 各 UBO の全メンバー。行列方向はファイルごとに既存の演算規約を保持 |
| ParticleUpdate | VKParticleUpdatePC と入出力 VKParticleGPU の stride・vec4 境界 |
| その他の Push と作品 SSBO | 宣言範囲・Descriptor のみ。実行時の要素数や作品内 C++ 型との一致は対象外 |
| Vertex | BuildVertexInput の location・32 bit 型・成分数、8 bit UNORM/SNORM 変換。インスタンス属性も同じ照合 |

UBO の上限は既存の Create に渡す sizeof(T) を基準にする。後から書き込まれた Descriptor の実測範囲は追跡しない。全プリセットと意図的な offset・stride・location・型の不一致を CTest で確認。

### Phase 4

Apple M4 Pro、macOS で確認した。

- CMake Debug、Xcode Debug の GL＋VK と VK 専用ビルドが成功。CMake の CTest は両構成とも 22/22。ShaderSelectionTests は一時プロジェクトで Game と Sandbox の同名ファイル、初回生成、片方の include のみ変更、選択解除と削除を確認した。ShaderReflectionTests は組み込みソースから検査漏れを検出し、選択中の作品バイナリも解析する。
- Material、PointCompute、Overlay、FirstLight は両対応 GL・VK と専用 VK、Upload は両構成 VK の計14実行に成功。同期検証エラーなし、回収記録の pending は全件 0。別実行で PointStep の想定寸法を32にし、実際の64との差をログに出して作成を拒否した。
- Release VK の Field 3枚と First Light 7枚が完全一致。Field は441・443・279、RTT は各14。GameApp は5,591,576 bytes（608 bytes 減）、nm で解析シンボルなし。
- Debug MaterialSmoke の最初の初期化で32パイプライン、64モジュールを解析。作成合計は119.831 → 108.452 ms、ウィンドウから初期化完了まで150 → 131 ms（通常版165 → 138 ms）。単発の参考値で、キャッシュや負荷を統制した速度比較ではない。

### 保守

[追加・診断手順](../../reference/toylib/06-render.md) を参照。更新時は [固定版](../../../ToyLib/External/SPIRV-Reflect/README.md) のコミット、ライセンスと同梱ヘッダーを一緒に更新し、実装は spirv_reflect_impl.h としてラッパーから一度だけ読み込む。Xcode では .inc が Pascal と判定されたため .h を使う。上記の正常系と負例、Release のシンボル検査を再実行する。

対象は信頼できるビルド成果物。完全な SPIR-V 妥当性検証は行わない。特殊化されたローカルサイズ、可変長 Descriptor 配列、32 bit 以外の頂点シェーダー入力は未対応。Windows・Linux の検証は未実施。
