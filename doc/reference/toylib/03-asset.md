# 第3章 Asset

[機能目次](README.md) · [宣言索引](headers.md) · [RAW 教材](../../toylib/README.md)

`AssetManager` はゲームで使うメッシュ、テクスチャ、音源、フォントを読み込み、取得済みのアセットをキャッシュします。

## マウントとキャッシュ

ファイルを取得するときは、第1引数にマウント名、第2引数にその配下の相対パスを指定します。ランチャーから起動したゲームでは、`InitGame()` の前に以下の3つが登録されます。

| マウント名 | 読み込み先 |
|---|---|
| `toy::Mount::Assets` | 作品の `Assets/` |
| `toy::Mount::Definitions` | 論理名は `Definitions/`。ゲーム側が定義ルートとフォルダーの対応を登録する。このリポジトリの既定の保存先は作品の `KitGear/` |
| `toy::Mount::ToyKit` | 共通の `ToyKit/Assets/` |

```cpp
auto* assets = GetAssetManager();
auto image = assets->GetTexture(toy::Mount::Assets, "Textures/player.png");
auto mesh = assets->GetMesh(toy::Mount::Definitions, "Models/hero.glb", true);
auto font = assets->GetFont(toy::Mount::ToyKit, "Font/Hermit-Bold.otf", 16);
auto path = assets->ResolvePath(toy::Mount::Assets, "Data/stage.json");

assets->Mount("Shared", "Game/Common");
auto frame = assets->GetTexture("Shared", "UI/frame.png");
```

マウントの登録はフォルダの存在を要求しません。未登録のマウント名や絶対パスを取得 API に渡すと `std::invalid_argument` が発生します。登録済みのマウントでファイルの読み込みに失敗した場合は `nullptr` が返ります。`ResolvePath` は存在確認をせずにパスを組み立てます。

JSON などの既存の論理パスはそのまま使えます。`SplitPath` は先頭の登録名を分離し、名前のない相対パスには `Assets` を補います。ファイルシステム上のパスが必要な場合は `ResolveLogicalPath` で変換します。予約名 `Definitions` と `ToyKit` が未登録の場合、`SplitPath` は空の組、`ResolveLogicalPath` は空のパスを返します。素材を取得する前にマウント名を確認してください。

```cpp
const auto [mount, relative] = assets->SplitPath(description.model);
auto model = assets->GetMesh(mount, relative);
```

共通素材を使う場合はアプリ側で初期化前にマウントします。ToyKit のゲームでは `ProjectPaths` が登録します。ToyLib 単体では `Application::Initialize()` による共通素材の自動登録はありません。

`auto mounts = assets.PinMounts();` で使用中のマウント表を保持できます。最後の参照を解放するまで、マウントの追加・変更・解除は `std::logic_error` になります。同じルートとディレクトリ割り当ての再指定、未登録名の解除は何も変更しません。参照を保持していても、明示的なキャッシュ解放は可能です。

`UnloadData(toy::Mount::Assets)` は作品素材だけ、`UnloadData()` は全体のキャッシュを解放します。同じ相対パスでもマウント名ごとにキャッシュされます。登録先を変更したり、`Unmount("Shared")` で登録を解除したりすると、そのマウントのキャッシュを破棄します。

同じマウント・相対パスでも、Mesh の座標系とフォントのポイントサイズは別々にキャッシュされます。区切り文字、重複するスラッシュ、単独の `.` は揃えます。`..` はディレクトリ変換後の解決に残します。マウント先とディレクトリ設定が同じ場合、再登録してもキャッシュは維持されます。

### 使わなくなったアセットの回収

通常の取得ではキャッシュと利用側が `shared_ptr` でアセットを共有します。シーンの切り替え時など、前の描画キューを使い終えた後にメインスレッドで明示的に回収できます。

```cpp
auto* assets = GetAssetManager();
const auto removed = assets->CollectUnused();
const auto stats = assets->GetStats();
```

`CollectUnused()` はキャッシュだけが所有する項目を外し、取り除いた件数を返します。Mesh を先に処理するため、Material の解放で参照がなくなった Texture も同時に回収できます。再生中の効果音はソースが参照を保持します。GPU メモリが実際に解放される時期は Renderer の処理に従います。自動回収はありません。

`UnloadData` やマウント変更でキャッシュから外した後も、取得済みの共有参照は有効です。その後の取得では新しいインスタンスを読み込みます。アプリ終了時は描画・音声・フォントの各システムが停止する前に参照を手放してください。

### F4 の Assets

種類別件数と Cache only は現在のキャッシュの状態です。Cache only はその時点の単独所有数で、依存先も回収される場合は `CollectUnused()` の戻り値と異なります。Cache hits、Cache misses、Load failures は AssetManager の生成からの累計で、キャッシュを消去してもリセットされません。読み込み失敗はミスにも含まれ、次回の取得で再試行します。マウント指定などの引数エラーは集計対象外です。

## アセットの取得

| API | 挙動 |
|---|---|
| `Application::GetAssetManager()` | ゲームとシステムで共用するアセットマネージャーを取得します。 |
| `GetMesh(mount, fileName, isRightHanded = false)` | モデルを `std::shared_ptr<Mesh>` で取得します。 |
| `GetTexture(mount, fileName)` / `GetEmbeddedTexture(nameKey, data, dataSize)` | ファイルまたは埋め込みデータからテクスチャを取得します。 |
| `GetSoundEffect(mount, fileName)` / `GetMusic(mount, fileName)` | 効果音または楽曲情報を取得します。PCM を直接読む場合は、再生ごとに MusicDecoder を作り、Open(music->GetFilePath()) の成功後に ReadChunk と Rewind を使います。 |
| `GetFont(mount, fileName, pointSize)` | 指定したポイントサイズのフォントを取得します。 |
| `GetWhite1x1Texture()` / `GetRoundedRectTexture(radius, lineWidth)` | 白い単色テクスチャや、UI の枠などに使える角丸テクスチャを取得します。 |

ファイル名は、アセットマネージャーの基準パスに対する相対パスで指定します。ファイルの読み込みに失敗する可能性があるため、結果を確認してから描画や再生に渡します。

[AssetManager.h](../../../ToyLib/include/Asset/AssetManager.h)

## アセットの型

| API | 挙動 |
|---|---|
| `Mesh` / `VertexArray` | モデルのデータと、頂点・インデックスのジオメトリを表します。 |
| `Mesh::HasAnimation()` / `AnimationClip` | メッシュにアニメーションがあるかを調べます。`AnimationClip` はアニメーションデータを表します。 |
| `Material::SetDiffuseMap(texture)` / `SetDiffuseColor(color)` | マテリアルの拡散テクスチャや色を設定します。 |
| `Texture::LoadIndexedPixels(width, height, indices, palette)` | 左上から行順に並べた8ビット色番号と、最大256色の RGBA パレットからテクスチャを生成します。 |
| `Texture::GetWidth()` / `GetHeight()` | テクスチャの寸法を取得します。 |
| `TextFont::IsValid()` / `GetPointSize()` | フォントの有効性とポイントサイズを取得します。 |

取得したアセットは描画コンポーネントなどに渡して使います。アニメーション再生は [Engine Runtime](02-engine-runtime.md)、音源の再生は [Audio](10-audio.md) を参照してください。

[Mesh.h](../../../ToyLib/include/Asset/Geometry/Mesh.h) · [VertexArray.h](../../../ToyLib/include/Asset/Geometry/VertexArray.h) · [AnimationClip.h](../../../ToyLib/include/Asset/Animation/AnimationClip.h) · [Material.h](../../../ToyLib/include/Asset/Material/Material.h) · [Texture.h](../../../ToyLib/include/Asset/Material/Texture.h) · [TextFont.h](../../../ToyLib/include/Asset/Font/TextFont.h)

## 使用例

モデルを読み込み、成功したときに Actor に描画コンポーネントを追加します。

```cpp
#include "ToyLib.h"

void AttachModel(toy::Actor& actor, const std::string& path)
{
    auto mesh = actor.GetApp()->GetAssetManager()->GetMesh(toy::Mount::Assets, path);
    if (mesh)
    {
        actor.CreateComponent<toy::MeshComponent>()->SetMesh(mesh);
    }
}
```


`LoadIndexedPixels` には `width * height` 個の色番号と、1〜256色の `toy::Rgba8` を渡します。各色は赤・緑・青・アルファの順で、アルファ 0 は透明です。寸法、配列長、パレットのサイズ、色番号が不正な場合は既存のテクスチャを保持して `false` を返します。
