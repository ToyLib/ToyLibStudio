#pragma once

#include <set>

namespace toy::kit
{
// シーンをまたぐ加入記録。同行条件や離脱の時期は作品側で決める。
template<class Id>
class PartyRoster
{
public:
    bool Recruit(const Id& id) { return mMembers.insert(id).second; }
    bool Dismiss(const Id& id) { return mMembers.erase(id) != 0; }
    bool Has(const Id& id) const { return mMembers.contains(id); }
    void Clear() { mMembers.clear(); }
    const std::set<Id>& Members() const { return mMembers; }

private:
    std::set<Id> mMembers;
};
}
