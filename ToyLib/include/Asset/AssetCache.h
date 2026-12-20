#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <variant>

namespace toy::detail {

struct CacheStats
{
    size_t entries{}, unused{};
    uint64_t hits{}, misses{}, failures{};
};

// 同じ文字列でもファイル、モデル内の画像、組み込み画像は別のリソース。
enum class TextureSource { File, Embedded, Builtin };

// Option はアセットごとに型を決める。パスへの文字列連結に依存せず、
// マウント単位の破棄と、読み込み条件を含む同一性の判定を分ける。
template<class T, class Option = std::monostate>
class AssetCache
{
public:
    struct Key
    {
        std::string mount;
        std::string path;
        Option option{};
        bool operator==(const Key&) const = default;
    };

    template<class Load>
    std::shared_ptr<T> Get(Key key, Load load)
    {
        if (auto it = mItems.find(key); it != mItems.end())
        {
            ++mHits;
            return it->second;
        }
        ++mMisses;

        // ロード中に別アセットを要求できるよう、成功した時点で初めて登録する。
        // 失敗は保存せず、ファイルを修正した後の再試行を許す。
        auto value = std::make_shared<T>();
        if (!load(*value))
        {
            ++mFailures;
            return {};
        }
        return mItems.try_emplace(std::move(key), std::move(value)).first->second;
    }

    CacheStats Stats() const
    {
        CacheStats result{mItems.size(), 0, mHits, mMisses, mFailures};
        for (const auto& entry : mItems)
        {
            if (entry.second.use_count() == 1)
            {
                ++result.unused;
            }
        }
        return result;
    }

    void Clear(const std::string& mount)
    {
        std::erase_if(mItems, [&](const auto& entry) { return entry.first.mount == mount; });
    }

    void Erase(const Key& key) { mItems.erase(key); }

    void Clear() { mItems.clear(); }

    size_t CollectUnused()
    {
        return std::erase_if(mItems, [](const auto& item) { return item.second.use_count() == 1; });
    }

private:
    struct Hash
    {
        size_t operator()(const Key& key) const
        {
            return std::hash<std::string>{}(key.path)
                ^ (std::hash<std::string>{}(key.mount) << 1)
                ^ (std::hash<Option>{}(key.option) << 2);
        }
    };
    uint64_t mHits{}, mMisses{}, mFailures{};
    std::unordered_map<Key, std::shared_ptr<T>, Hash> mItems;
};

} // namespace toy::detail
