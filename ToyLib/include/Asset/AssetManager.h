#pragma once
#include "Asset/AssetMountTable.h"
#include "Asset/AssetCache.h"
#include "Asset/Geometry/PrimitiveCache.h"
#include <memory>
#include <filesystem>
#include <string>
#include <cstdint>
#include <utility>

namespace toy {

struct AssetStats
{
    size_t textures{}, meshes{}, soundEffects{}, music{}, fonts{}, unused{};
    uint64_t hits{}, misses{}, failures{};
};

//=====================================================================
// AssetManager
//
// ゲーム内で共有するアセットの読み込みとキャッシュを管理する。
//  - テクスチャ、メッシュ、サウンド、音楽、フォント をキャッシュ管理
//  - マウント、パス、読み込み条件が一致するアセットを共有
//  - Embedded Texture（glTF の埋め込み画像）にも対応
//
// ※ ゲーム開始時に Application がインスタンスを保持し、
//    各 Actor / Component は必要に応じて AssetManager 経由で読み込む。
//=====================================================================
class AssetManager
{
public:
    AssetManager();
    AssetManager(const AssetManager&) = delete;
    AssetManager& operator=(const AssetManager&) = delete;
    virtual ~AssetManager();
    geometry::PrimitiveCache& GetPrimitiveCache() { return mPrimitives; }

    //=========================================================
    // メッシュ（glTF / GLB）取得
    //  - キャッシュされたものがあれば再利用
    //  - isRightHanded : 右手座標系モデル対応
    //=========================================================
    std::shared_ptr<class Mesh> GetMesh(const std::string& mount, const std::string& path,
                                        bool isRightHanded = false);

    // 表示中のメッシュは保持し、次回の取得時にファイルを読み直す。
    void InvalidateMesh(const std::string& logicalPath);

    //=========================================================
    // テクスチャ取得（PNG, JPG, DDS など）
    //=========================================================
    std::shared_ptr<class Texture> GetTexture(const std::string& mount, const std::string& path);

    //=========================================================
    // Embedded Texture 取得（glTF / GLB 内の画像データ）
    // nameKey : 識別用キー（"_EMBED_0" など）
    //=========================================================
    std::shared_ptr<class Texture> GetEmbeddedTexture(const std::string& nameKey,
                                                      const uint8_t* data,
                                                      size_t dataSize);
    //=========================================================
    // 白 1x1 テクスチャ生成
    // 識別キー不要
    //=========================================================
    std::shared_ptr<class Texture> GetWhite1x1Texture();
    // 足元影用の黒い円。中心から外側へ透明になる。
    std::shared_ptr<class Texture> GetSoftShadowTexture();

    //=========================================================
    // 角丸矩形テクスチャ生成（白、アンチエイリアス付き）
    //  - UI の 9-slice 用。色は描画側（Tint）で付ける
    //  - lineWidth == 0 : 塗りつぶし
    //    lineWidth >  0 : 枠線のみ（太さ lineWidth px）
    //  - サイズは (radius * 2 + 4) 四方。9-slice の角は radius px
    //=========================================================
    std::shared_ptr<class Texture> GetRoundedRectTexture(int radius, int lineWidth = 0);

    //=========================================================
    // 効果音（SE）
    //=========================================================
    std::shared_ptr<class SoundEffect> GetSoundEffect(const std::string& mount, const std::string& path);

    //=========================================================
    // BGM（Music）
    //=========================================================
    std::shared_ptr<class Music> GetMusic(const std::string& mount, const std::string& path);

    //=========================================================
    // フォント（TextFont）
    //=========================================================
    std::shared_ptr<class TextFont> GetFont(const std::string& mount, const std::string& path, int pointSize);

    void Mount(const std::filesystem::path& root) { Mount(toy::Mount::Assets, root); }
    // マウント直下の論理ディレクトリ名を、任意の相対ディレクトリへ対応付ける。
    using Directories = AssetMountTable::Directories;
    using MountPoint = AssetMountTable::MountPoint;
    // 参照を保持している間、マウント表の変更を拒否する。同じ設定の再指定は許可する。
    [[nodiscard]] std::shared_ptr<const AssetMountTable> PinMounts() const { return mMounts; }
    const AssetMountTable& Mounts() const { return *mMounts; }
    const MountPoint* FindMount(const std::string& name) const { return mMounts->Find(name); }
    void Mount(const std::string& name, const std::filesystem::path& root, Directories directories = {});
    // 登録を解除すると、そのマウントのキャッシュも外れる。
    // 呼び出し側が shared_ptr を保持しているアセットは最後の参照がなくなるまで残る。
    void Unmount(const std::string& name);
    // 未登録のマウント名は std::invalid_argument。
    std::filesystem::path ResolvePath(const std::string& mount, const std::filesystem::path& path) const;

    // JSON・モデル等の既存の論理パス用。登録名のない相対パスは Assets 配下。
    std::pair<std::string, std::string> SplitPath(const std::string& logical) const;
    std::filesystem::path ResolveLogicalPath(const std::filesystem::path& logical) const;
    std::string GetAssetsPath() const { return ResolvePath(toy::Mount::Assets, {}).string(); }

    // シーン切り替えなど、描画キューの消費後にメインスレッドから明示的に呼ぶ。
    // キャッシュだけが持つアセットを解放し、取り除いたエントリー数を返す。
    size_t CollectUnused();

    // 現在の件数と、生成時からの累計を返す。単独所有の判定は全エントリーを走査する。
    AssetStats GetStats() const;

    // 共有中でもキャッシュから外す。呼び出し元の shared_ptr は引き続き有効。
    // 引数なしは組み込み画像も含む全キャッシュが対象。
    // マウント先を維持したまま、指定した名前のキャッシュだけを空にする。
    void UnloadData(const std::string& name);
    void UnloadData();

private:
    detail::AssetCache<Mesh, bool> mMeshes;
    detail::AssetCache<Texture, detail::TextureSource> mTextures;
    detail::AssetCache<SoundEffect> mSoundEffects;
    detail::AssetCache<Music> mMusics;
    detail::AssetCache<TextFont, int> mTextFonts;
    geometry::PrimitiveCache mPrimitives;
    std::shared_ptr<AssetMountTable> mMounts = std::make_shared<AssetMountTable>();

};

} // namespace toy
