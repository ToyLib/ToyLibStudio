# ToyGen API リファレンス

[宣言索引](headers.md) · [球体を表示する完成例](../../toygen/README.md#最小例)

## 描画方法を選ぶ

- 画面の座標で図形を描くときは [Canvas2D](../../../ToyGen/include/ToyGen/Canvas2D.h)、立体と照明には [Scene3D](../../../ToyGen/include/ToyGen/Scene3D.h) を使います。
- 大量の点は [点群の描画](#点群の描画) を選びます。GL でも起動する作品では Compute を生成できなかった場合の更新方法を決めてください。

## アプリと基本操作

[ドキュメント総合目次](../../README.md)

`ToyGen/ToyGen.h` をインクルードします。座標・色は `Vector2` / `Vector3`、色の各成分は 0〜1 です。

| API | 用途 |
|---|---|
| `App::InitGame` / `ProcessInput` / `UpdateGame` | シーン初期化、入力、秒単位のフレーム更新をオーバーライドする |
| `AddObject` / `AddSphere` | シーンに Actor を追加する。球体の標準半径は 1。戻り値に位置・回転・倍率を設定できる |
| `SetSceneStyle` / `AddPointLight` | 背景、環境光、ブルームと点光源を指定する |
| `AddComputeProgram(name, bindings, constantBytes)` | 複数のバッファを共有する Vulkan 計算を作る。OpenGL は空の optional を返す |
| `AddPointCompute(name, initial)` | Vulkan で点群を初期化する。OpenGL は空の optional を返す |
| `PointCompute::Dispatch(dt)` / `Reset(initial)` | 1 ステップの実行を予約する。Reset は未実行の予約を取り消して初期値を転送する |
| `PointCloud::SetSource(compute)` | GPU の最新の点群を直接描画する。SetPoints で CPU 入力に戻せる |
| `ComputeShaderPath(name)` | 作品内の .comp 名からビルド済み SPIR-V のパスを取得する |
| `AddPointCloud(maxPoints)` | ワールド座標に発光する点群を追加する。深度テストあり、深度書き込みなし、加算合成 |
| `PointCloud::SetPoints` / `Count` / `SetVisible` | 先頭から上限までをコピーし、空なら消す。Count は保持中の点数。非表示にしても点列は保持する |
| `AddLines` / `AddTriangles` | 2 頂点で線分、3 頂点で三角形を描く。線分の不透明度は第 3 引数で指定できる（既定値は 1） |
| `Lines::SetPosition` / `SetVisible` | `AddLines` で作った線分群のワールド位置と表示を変える。頂点は位置からの相対座標 |
| `Lines::SetEndpoints` | 線分の頂点を差し替える。空または奇数個の頂点を渡すと線分が消える。既存の頂点を差し替える際は GPU の完了を待つ |
| `Lines::SetPolyline` | ローカル座標の点列を順につなぐ。2 点未満なら表示を消し、3 点以上で `closed = true` を指定すると閉じる。更新時の GPU 転送は描画側が扱う |
| `AddTrail` / `Trail::SetPoints` | 色と不透明度が尾から頭へ変わる軌跡を作る。`SetPoints` には古い点から順に渡す |
| `Gradient` / `SmoothStep` | `ToyGen/Gradient.h` にある色の勾配と補間。`Gradient::At` は位置に応じた色を返す |
| `AddOrbitCamera` | カメラを有効にする。入力時に `Navigate`、更新時に `Aim` を呼ぶ |
| `Pressed` / `KeyDown` / `MousePressed` | キーは `toy::Key`、マウスは `toy::MouseButton` で指定する。順に押下フレーム、押下中、クリック開始を判定する |
| `ReadMove2D` | WASD と矢印キーをまとめて読み取る。右が +X、上が +Y。同じ方向のキーは重複せず、反対方向は相殺する。斜め入力もベクトルの長さは 1 |
| `Pointer` / `Project` | マウス位置と投影点を、HUD と同じ仮想座標で返す。変換できない場合は空になる |
| `MakePixelArt` / `PixelArt::ApplyTo` | 文字で描いたドット絵と RGBA パレットからテクスチャを生成し、同じ絵を複数のスプライトに設定する |
| `Grid2D::Cell` / `CellAt` | `ToyGen/Canvas2D.h` にある格子座標の変換。列・行から左上座標を求め、逆方向は仮想座標と盤面の列数・行数からセルを求める |
| `Canvas2D::AddCellGrid` / `CellGrid2D` | 色付きの正方形セルを格子状に作り、`Set` で色を置き、`Clear` で空にする |
| `AddLabel` / `AddHudText` | 3D ラベルと画面固定のテキストを追加する。それぞれ `Place` と `SetText` で更新する |
| `MakeSphere` / `MakeRing` | 描画可能な球体と環状の頂点配列を生成する。球体は複数の Actor で共有できる |
| `MakeFlatMesh` | 三角形ごとの面法線を持つ頂点配列を作る。入力は表側から反時計回りになる 3 頂点の繰り返し。描画用インデックスは ToyLib が調整する |
| `MakeBox` | 指定した全幅・全高・奥行きの直方体を、ローカル原点を中心に生成する。寸法には有限の正値を指定する |
| `AddVisualObject` / `AttachObjectVisual` | Actor を新規作成／既存 Actor を使い、外観と操作用の `ObjectVisual` を取得する |
| `AttachVisual` | Actor に外観を追加する。戻り値は `Model`、`Texture`、`Procedural`、`None` |
| `SetAssetRoot` | 相対アセットパスの基準を指定する。空文字なら実行ディレクトリを基準にする |
| `Clock` | `Advance` で経過秒を進める。倍率変更、一時停止、初期化が可能 |
| `FixedStepper` | 一定のステップ幅と 1 回の上限回数を指定し、`Advance` で今回進める回数を得る。1 ステップ未満の時間は持ち越し、上限を超える整数ステップは破棄する。`Reset` で持ち越しを消す |
| `PlanSubsteps` | フレーム時間を上限以下の等しい小ステップに分け、回数と 1 ステップの秒数を返す。回数の上限を超える時間は繰り越さず破棄する |
| `PlatformTop` / `FindLanding` | XZ 平面に平行な矩形の足場を表す。下降する点が足場上面を横切る最初の位置と足場のインデックスを返す |
| `SpheresOverlap` | 各球の中心と半径から重なりを判定する。接する球も含む |
| `SweepSpheres` | 直線移動する2球の最初の接触時刻を、区間の始点を 0、終点を 1 とした割合で返す |

`Appearance::unlitStyle` は `lit = false` の手続き形状とテクスチャに適用します。不透明度は 0〜1、深度書き込みと背面カリングは個別に指定できます。既定値は不透明度 1、深度書き込みあり、両面描画です。

モデルを読み込めなければ、パスを出力して手続き形状と任意のテクスチャを使います。テクスチャを読み込めなければ指定色を使います。`None` はモデルも手続き形状も用意できない場合です。

図形の生成と GPU への転送には [ToyLib の PrimitiveMesh](../../../ToyLib/include/Asset/Geometry/PrimitiveMesh.h) を使います。
`AddSphere` は同じアプリ内で単位球の頂点配列を共有し、Actor の倍率で半径を変えます。
`MakeSphere`、`MakeRing`、`MakeBox`、`MakeFlatMesh` は呼び出すたびに頂点配列を作ります。複数の Actor に同じ形状を付ける場合は戻り値を再利用できます。

`MakeFlatMesh` は縮退面をスキップし、入力の頂点数が 3 の倍数でない場合や有効な面がない場合に空を返します。従来の `ToyGen/Scene3D.h` からも呼び出せます。旧版でカリング補正のために渡していた第 2 引数は不要です。

`FixedStepper::Advance` は入力時間やステップ幅が有限の正値でない場合、または上限回数が 0 の場合に 0 を返します。

`PlanSubsteps` は入力時間やステップ時間の上限が有限の正値でない場合、または回数の上限が 0 の場合に 0 ステップを返します。`PlatformTop::ContainsXZ` は Y を使わず、矩形の端を含みます。`FindLanding` は交差時点の XZ 座標を判定し、重なる同じ高さの足場からは引数の並び順で最初の足場を選びます。`SpheresOverlap` には有限の非負半径を指定します。

`SweepSpheres` は各球に有限の座標と非負の有限半径を指定します。開始時点で接触していれば 0、区間内に接触がなければ空を返します。半径 0 は点として扱います。

`AddTrail` には色の勾配、尾と頭の不透明度、描画する最大の点数、帯の数（既定 6、1 未満は 1）を渡す。軌跡は帯に分けて描き、各帯は中央の位置の色と不透明度を使う。帯は頭側から埋まるため、点が最大数に満たなければ尾側の帯は空になり、最大数を超えた古い点は無視される。点が 2 未満なら全体が消える。

`Gradient` は位置の昇順に並べ替えた停止点で線形補間し、端の外側は端の色を保つ。停止点がなければ黒を返す。`SmoothStep(from, to, x)` は両端で傾きが 0 の補間で、範囲外は 0 か 1 に収まる。`from` が `to` 以上のときは境界での階段になる。

`ObjectVisual` は `Source()` で採用した外観を返す。`SetPosition` と `SetRotation` は Actor を、`SetVisible` は追加した描画コンポーネントを操作する。`SetScale` は Actor の倍率を変える。`SetColor` は手続き形状の色を変え、`SetOpacity`（0〜1）は照明なしの手続き形状だけに効く。モデルとテクスチャ付きの外観は色と不透明度の変更を無視する。ハンドルを複製した場合、色と不透明度は複製ごとに保持するため、1 つのハンドルから変更する。作成できなかった場合は `Source()` が `None` になり、操作は何も行わない。ハンドルは Actor と描画コンポーネントの存続期間内で使う。

`MakePixelArt` に渡す各行は同じ幅に揃え、使う文字すべてを最大256色のパレットに登録します。RGBA の各成分は 0〜255 で、透明な画素にはアルファ 0 を指定します。入力が無効な場合やテクスチャを作成できなかった場合は空のハンドルを返し、空のハンドルを適用するとスプライトのテクスチャが外れます。生成した画像はシーンが保持するため、ゲーム側のハンドルに個別の終了処理は不要です。

`Grid2D::CellAt` は左端と上端を含み、右端と下端を含みません。盤面外やセル間隔が正の有限値でない場合は空を返します。`Pointer()` で取得した仮想座標をそのまま渡せます。

`AddCellGrid` には左上のセルの座標、列数、行数、セルの一辺、セル間の隙間、描画順を渡します。作成直後のセルはすべて空で、空のセルには背後の描画が見えます。盤面の外を指定した `Set` と `Clear` は何もしません。前回と同じ指定は描画を更新しないため、毎フレーム全セルに指定できます。`CellGrid2D` はムーブのみ可能です。

## 点群の描画

```cpp
auto cloud = AddPointCloud(36000);
std::vector<toygen::Point> stars;
stars.push_back({Vector3{0, 0, 0}, 8.f, Vector3{.4f, .7f, 1.f}, .9f});
cloud.SetPoints(stars);
```

各点の引数はワールド位置、直径（描画先のピクセル単位）、RGB、不透明度の順。カメラの距離で直径は変わりません。更新する作品は戻り値をメンバーに保持し、点列を変更したときに SetPoints を呼びます。描画時にフレーム用の領域に転送し、点群ごとにまとめて描画します。使用例は [FirstLight](../../../Game/FirstLight/FirstLight.cpp) にあります。

## 作品専用の Compute Shader

`toygen::App` の `InitGame()` 以降で使用できます。例えば `Shaders/VK/sim/Move.comp` を配置してビルドした場合、次の呼び出しで現在の作品のバイナリを参照できます。

```cpp
const auto path = ComputeShaderPath("sim/Move.comp");
```

戻り値は `std::filesystem::path` です。拡張子が .comp 以外の名前、ルート付きのパス、親ディレクトリ参照は `std::invalid_argument` になります。ファイルの存在確認、シェーダーのロード、GPU での実行は行いません。

ToyLib 側の同等の呼び出しは `GetAssetManager()->ResolvePath(toy::Mount::Shaders, "sim/Move.comp.spv")` です。作品のマウント時に SDL の実行ファイル基準パスと作品 ID で解決するため、作業ディレクトリや Game / Sandbox の配置に依存しません。

### 点群を Compute Shader で更新する

`Shaders/VK/Move.comp` に次の GLSL を置きます。1点は `toygen::Point` と同じ32バイトです。先頭の vec4 が位置と直径、次の vec4 が色と不透明度です。

```glsl
#version 460
layout(local_size_x=64) in;
struct Point { vec4 positionSize; vec4 colorOpacity; };
layout(std430,set=0,binding=0) readonly buffer InputPoints { Point src[]; };
layout(std430,set=0,binding=1) writeonly buffer OutputPoints { Point dst[]; };
layout(push_constant) uniform Step { float dt; uint count; } step;

void main()
{
    uint i = gl_GlobalInvocationID.x;
    if (i >= step.count) return;
    Point p = src[i];
    p.positionSize.x += step.dt;
    dst[i] = p;
}
```

このレイアウトとワークグループ幅は固定です。末尾の余分な呼び出しはシェーダーで除外し、有効な点は全フィールドを書き込んでください。シェーダーのレイアウトは自動検査されません。

```cpp
// toygen::App の派生クラスのメンバー
std::optional<toygen::PointCloud> cloud;
std::optional<toygen::PointCompute> compute;
std::vector<toygen::Point> points;

void InitGame() override
{
    AddOrbitCamera({}).Aim(Vector3::Zero);
    points.push_back({Vector3{-2,0,0}, 12.f, Vector3{.2f,.7f,1}, 1.f});
    cloud = AddPointCloud(points.size());
    compute = AddPointCompute("Move.comp", points);
    if (compute) cloud->SetSource(*compute);
    else cloud->SetPoints(points);
}

void UpdateGame(float dt) override
{
    if (compute) compute->Dispatch(dt);
    else {
        for (auto& p : points) p.position.x += dt;
        cloud->SetPoints(points);
    }
}
```

Vulkan では初期化と Reset のときだけ点列を転送します。Dispatch は秒単位の有限かつ非負の値を受け取り、0 秒または空の点群なら何もしません。複数回呼ぶと描画前に順番に実行し、最後の出力を頂点バッファとして参照します。停止中は Dispatch を省略します。表示の上限は AddPointCloud で指定し、計算対象は初期化または Reset で渡した全点です。

OpenGL では作品側が C++ の更新式を用意します。Vulkan でシェーダーの読み込みやパイプライン生成に失敗した場合は例外が発生します。

### 複数のバッファを共有する計算

FirstLight の `GpuCosmos.h` と `Shaders/VK/Galaxy.comp` が実例です。点群ひとつの更新には従来の AddPointCompute が使えます。

1. `AddComputeProgram("Galaxy.comp", 4, sizeof(Params))` で set 0 の連続する storage buffer 数（1〜4）と push constants のバイト数（4〜128、4の倍数）を指定します。C++ と GLSL のレイアウトは作品側で揃えます。
2. `program.Reset({ComputeStorage::Input<Star>(stars), ...})` で binding 0 から順に初期化します。Input は読み書き可能です。点群出力は `ComputeStorage::Points(count)` で確保し、Reset のたびに `cloud.SetSource(program, binding)` で接続します。最初の描画までに全点を書き込んでください。
3. `program.Dispatch(groups, params)` で X 方向のグループ数と定数を渡します。呼び出し順に実行されるため、定数で処理を選びながら同じバッファを更新できます。
4. CPU で計算したデータを既存のバッファの先頭へ送るには `program.Update(binding, bytes)` を使います。サイズは4バイトの倍数です。RGBA8 を出力した場合は `program.CopyRGBA8(binding, texture)` で同じ容量のピクセルから作成済みのテクスチャへコピーできます。両操作は Dispatch と同じキューに予約されます。
5. CPU に戻すときは `program.Download({std::as_writable_bytes(std::span{stars})})` のように先頭 binding から読み出します。未処理の計算の完了を待つので、通常の描画では使いません。

HUD などで集計値を表示する場合、Dispatch の後に `program.SampleCounter(binding, byteOffset, result)` を予約できます。4バイト境界にある uint32_t をフレーム完了後に取得します。呼び出し側で `std::shared_ptr<uint32_t>` を保持し、不要になったら破棄してください。結果は数フレーム遅れて反映されます。
