#pragma once
#include "Engine/Core/Component.h"
#include <algorithm>
#include <memory>
#include <vector>

namespace toy::detail {

// 所有と配信順を一か所で管理する。走査中の追加は最外の配信が終わってから公開する。
class ComponentCollection
{
    using Item = std::unique_ptr<Component>;
    std::vector<Item> mItems, mPending, mRetired;
    unsigned mDepth = 0;

    void Finish()
    {
        if (--mDepth || (mPending.empty() && mRetired.empty()))
        {
            return;
        }
        auto retired = std::move(mRetired);
        std::erase(mItems, nullptr);
        for (auto& item : mPending)
        {
            if (item)
            {
                Add(std::move(item));
            }
        }
        mPending.clear();
        // 一覧を確定してから retired を破棄。デストラクタからの操作も許容する。
    }

public:
    void Add(Item item)
    {
        if (mDepth)
        {
            mPending.push_back(std::move(item));
            return;
        }
        auto pos = std::upper_bound(mItems.begin(), mItems.end(), item->GetUpdateOrder(),
            [](int order, const Item& other) { return order < other->GetUpdateOrder(); });
        mItems.insert(pos, std::move(item));
    }

    void Remove(Component* target)
    {
        if (!target)
        {
            return;
        }
        for (auto* list : {&mItems, &mPending})
        {
            auto it = std::find_if(list->begin(), list->end(),
                [target](const Item& item) { return item.get() == target; });
            if (it == list->end())
            {
                continue;
            }
            auto removed = std::move(*it);
            removed->mAttached = false;
            if (mDepth)
            {
                mRetired.push_back(std::move(removed));
            }
            else
            {
                list->erase(it);
            }
            return;
        }
    }

    template<class Callback>
    void Visit(Callback callback)
    {
        struct Scope
        {
            ComponentCollection& owner;
            ~Scope() { owner.Finish(); }
        };
        ++mDepth;
        Scope scope{*this};
        for (const auto& item : mItems)
        {
            if (item && !callback(*item))
            {
                break;
            }
        }
    }

    template<class T>
    T* Find() const
    {
        for (const auto& item : mItems)
        {
            if (auto* match = dynamic_cast<T*>(item.get()))
            {
                return match;
            }
        }
        return nullptr;
    }

    template<class T>
    std::vector<T*> FindAll() const
    {
        std::vector<T*> result;
        for (const auto& item : mItems)
        {
            if (auto* match = dynamic_cast<T*>(item.get()))
            {
                result.push_back(match);
            }
        }
        return result;
    }
};
} // namespace toy::detail
