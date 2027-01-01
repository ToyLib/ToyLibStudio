#pragma once

#include "Utils/Log.h"

namespace toy::kit::detail {

// 配置の type から生成関数を選ぶ。未登録の項目は警告を出して飛ばし、残りの配置を続ける。
template<class Registry>
void PlaceRegistered(const auto& items, const Registry& factories)
{
    for (const auto& item : items)
    {
        if (auto it = factories.find(item.type); it != factories.end())
        {
            it->second(item);
        }
        else
        {
            toy::LogWarn("Unregistered layout type: %s", item.type.c_str());
        }
    }
}

} // namespace toy::kit::detail
