#pragma once

#include "KitWorld/Prefab/TargetHandle.h"
#include <functional>
#include <string>
#include <vector>

namespace toy::kit {

struct InteractionDesc
{
    float radius{2.f};
    std::string prompt;
    // ヒント表示と入力時に評価する。登録内容やゲームの状態は変更しない。
    std::function<bool()> available;
    std::function<void()> onInteract;
};

// 各対象の radius 内で操作可能な相手のうち、高さを含む距離が最も近い相手を選ぶ。
// 同距離なら先に登録した相手を優先する。
class InteractionList
{
public:
    // 実行処理が未指定の場合や、半径が負または有限でない場合は登録しない。
    void Add(Prefab& target, InteractionDesc desc);
    // 候補がなければ nullptr。戻り値は次の Add や Clear をまたいで保持しない。
    const InteractionDesc* Find(const Prefab* player) const;
    // HUD が案内した登録を記録する。入力直前に候補が変わったら別の操作へ転送しない。
    const InteractionDesc* Hint(const Prefab* player);
    bool TryInteract(const Prefab* player) const;
    void Clear() { mEntries.clear(); mHint = 0; }

private:
    struct Entry
    {
        size_t id;
        TargetHandle target;
        InteractionDesc desc;
    };
    const Entry* Select(const Prefab* player) const;
    size_t mNextId{1};
    size_t mHint{};
    std::vector<Entry> mEntries;
};

} // namespace toy::kit
