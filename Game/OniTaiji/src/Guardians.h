#pragma once

#include <array>
#include <set>
#include <string_view>

namespace onitaiji {

enum class Guardian { Inumaru, Hisui, Sarukichi };

struct GuardianDesc
{
    Guardian id;
    const char* region;
    const char* enemy;
    const char* companion;
    const char* name;
    const char* scenario;
    const char* travel;
};

// 討伐する地域の順。次の地域から同行する。
inline constexpr std::array<GuardianDesc, 3> kGuardians{{
    {Guardian::Inumaru, "Field", "Inumaru", "InumaruCompanion", "犬丸", "MasterTalk", "offer"},
    {Guardian::Hisui, "Snow", "Hisui", "HisuiCompanion", "翡翠", "SnowMasterTalk", "return"},
    {Guardian::Sarukichi, "Mountain", "Sarukichi", "SarukichiCompanion", "猿吉", "MountainMasterTalk", "summit"}
}};

class Guardians
{
public:
    bool Recruit(Guardian id) { return mJoined.insert(id).second; }
    bool Has(Guardian id) const { return mJoined.contains(id); }
    // 仲間になる前に桃を入手できるので、加入と取得は別々に記録する。
    bool HasPeach(Guardian id) const { return mPeaches.contains(id); }
    void RecordPeach(Guardian id) { mPeaches.insert(id); }
    bool HasAllPeaches() const { return mPeaches.size() == kGuardians.size(); }

    void Clear()
    {
        mJoined.clear();
        mPeaches.clear();
    }

    bool Accompanies(Guardian id, std::string_view scene) const
    {
        if (!Has(id))
        {
            return false;
        }
        if (scene == "Onigashima")
        {
            return true;
        }
        for (const auto& boss : kGuardians)
        {
            if (scene == boss.region)
            {
                return id < boss.id;
            }
        }
        return false;
    }

private:
    std::set<Guardian> mJoined;
    std::set<Guardian> mPeaches;
};

} // namespace onitaiji
