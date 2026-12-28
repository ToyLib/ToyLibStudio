#include "Utils/Log.h"
#include <limits>
#include <stdexcept>
#include "Asset/AssetManager.h"
#include "Asset/Material/Texture.h"
#include "Asset/Geometry/Mesh.h"
#include "Asset/Audio/SoundEffect.h"
#include "Asset/Audio/Music.h"
#include "Asset/Font/TextFont.h"
#include <algorithm>
#include "BuiltinTextures.h"
#include <string>

namespace toy {

AssetManager::AssetManager() = default;
AssetManager::~AssetManager()
{
    UnloadData();
}

void AssetManager::Mount(const std::string& name, const std::filesystem::path& root, Directories directories)
{
    if (mMounts.use_count() > 1)
    {
        const auto* current = FindMount(name);
        if (current && current->root == root && current->directories == directories)
        {
            return;
        }
        throw std::logic_error("Cannot change an active asset mount: " + name);
    }
    if (mMounts->Mount(name, root, std::move(directories)))
    {
        UnloadData(name);
    }
}

void AssetManager::Unmount(const std::string& name)
{
    if (mMounts.use_count() > 1 && FindMount(name))
    {
        throw std::logic_error("Cannot remove an active asset mount: " + name);
    }
    if (mMounts->Unmount(name))
    {
        UnloadData(name);
    }
}

std::filesystem::path AssetManager::ResolvePath(const std::string& mount, const std::filesystem::path& path) const
{
    return mMounts->ResolvePath(mount, path);
}

std::pair<std::string, std::string> AssetManager::SplitPath(const std::string& logical) const
{
    return mMounts->SplitPath(logical);
}

std::filesystem::path AssetManager::ResolveLogicalPath(const std::filesystem::path& logical) const
{
    return mMounts->ResolveLogicalPath(logical);
}

AssetStats AssetManager::GetStats() const
{
    AssetStats result;
    const auto tally = [&](const detail::CacheStats& stats) {
        result.unused += stats.unused;
        result.hits += stats.hits;
        result.misses += stats.misses;
        result.failures += stats.failures;
        return stats.entries;
    };
    result.textures = tally(mTextures.Stats());
    result.meshes = tally(mMeshes.Stats());
    result.soundEffects = tally(mSoundEffects.Stats());
    result.music = tally(mMusics.Stats());
    result.fonts = tally(mTextFonts.Stats());
    return result;
}

size_t AssetManager::CollectUnused()
{
    // Mesh が Material 経由で保持していた Texture も同じ呼び出しで回収する。
    size_t removed = mMeshes.CollectUnused();
    removed += mTextures.CollectUnused();
    removed += mMusics.CollectUnused();
    removed += mSoundEffects.CollectUnused();
    removed += mTextFonts.CollectUnused();
    return removed;
}

void AssetManager::UnloadData(const std::string& name)
{
    if (name.empty())
    {
        return; // 空のマウントは組み込み画像専用。
    }
    mMeshes.Clear(name);
    mTextures.Clear(name);
    mMusics.Clear(name);
    mSoundEffects.Clear(name);
    mTextFonts.Clear(name);
}

void AssetManager::UnloadData()
{
    mPrimitives.Clear();
    mMeshes.Clear();
    mTextures.Clear();
    mMusics.Clear();
    mSoundEffects.Clear();
    mTextFonts.Clear();
}

void AssetManager::InvalidateMesh(const std::string& logicalPath)
{
    const auto [mount, path] = SplitPath(logicalPath);
    const auto relative = mMounts->Relative(mount, path);
    for (bool rightHanded : {false, true})
    {
        mMeshes.Erase({mount, relative, rightHanded});
    }
}

std::shared_ptr<Mesh> AssetManager::GetMesh(const std::string& mount, const std::string& path, bool isRightHanded)
{
    const auto relative = mMounts->Relative(mount, path);
    return mMeshes.Get({mount, relative, isRightHanded}, [&](Mesh& asset) {
        return asset.Load(mount + "/" + relative, this, isRightHanded);
    });
}

std::shared_ptr<Texture> AssetManager::GetTexture(const std::string& mount, const std::string& path)
{
    const auto relative = mMounts->Relative(mount, path);
    return mTextures.Get({mount, relative}, [&](Texture& asset) {
        return asset.Load(mount + "/" + relative, this);
    });
}

std::shared_ptr<SoundEffect> AssetManager::GetSoundEffect(const std::string& mount, const std::string& path)
{
    const auto relative = mMounts->Relative(mount, path);
    return mSoundEffects.Get({mount, relative}, [&](SoundEffect& asset) {
        return asset.Load(mount + "/" + relative, this);
    });
}

std::shared_ptr<Music> AssetManager::GetMusic(const std::string& mount, const std::string& path)
{
    const auto relative = mMounts->Relative(mount, path);
    return mMusics.Get({mount, relative}, [&](Music& asset) {
        return asset.Load(mount + "/" + relative, this);
    });
}

std::shared_ptr<TextFont> AssetManager::GetFont(const std::string& mount, const std::string& path, int pointSize)
{
    const auto relative = mMounts->Relative(mount, path);
    return mTextFonts.Get({mount, relative, pointSize}, [&](TextFont& asset) {
        const auto file = ResolvePath(mount, relative).string();
        if (asset.Load(file, pointSize))
        {
            return true;
        }
        LogError("[AssetManager] Failed to load font: %s (size: %d)", file.c_str(), pointSize);
        return false;
    });
}

std::shared_ptr<Texture> AssetManager::GetEmbeddedTexture(const std::string& nameKey,
                                                           const uint8_t* data, size_t dataSize)
{
    const auto [mount, path] = SplitPath(nameKey);
    return mTextures.Get({mount, path, detail::TextureSource::Embedded}, [&](Texture& texture) {
        return data && dataSize && dataSize <= std::numeric_limits<int>::max()
            && texture.LoadFromMemory(data, static_cast<int>(dataSize));
    });
}

std::shared_ptr<Texture> AssetManager::GetSoftShadowTexture()
{
    return mTextures.Get({{}, "SoftShadow", detail::TextureSource::Builtin}, BuiltinTextures::SoftShadow);
}

std::shared_ptr<Texture> AssetManager::GetWhite1x1Texture()
{
    return mTextures.Get({{}, "White", detail::TextureSource::Builtin}, BuiltinTextures::White);
}

std::shared_ptr<Texture> AssetManager::GetRoundedRectTexture(int radius, int lineWidth)
{
    radius = std::max(radius, 1);
    lineWidth = std::clamp(lineWidth, 0, radius);
    const auto key = "RoundedRect/" + std::to_string(radius) + "/" + std::to_string(lineWidth);
    return mTextures.Get({{}, key, detail::TextureSource::Builtin}, [&](Texture& texture) {
        return BuiltinTextures::RoundedRect(texture, radius, lineWidth);
    });
}

} // namespace toy
