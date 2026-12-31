#pragma once

#include <array>
#include <set>
#include <string_view>

namespace onitaiji {

// 仲間の表示倍率。中ボスと儀式の守護獣は元の大きさ。
inline constexpr float kCompanionScale{.5f};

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
    const char* awakening;
    const char* particle;
    const char* message;
};

// 討伐する地域の順。次の地域から同行する。
inline constexpr std::array<GuardianDesc, 3> kGuardians{{
    {Guardian::Inumaru, "Field", "Inumaru", "InumaruCompanion", "犬丸", "MasterTalk", "offer",
     "GrasslandGuardian", "PeachLife", "草原の守護獣・犬丸の力がよみがえった"},
    {Guardian::Hisui, "Snow", "Hisui", "HisuiCompanion", "翡翠", "SnowMasterTalk", "return",
     "SnowGuardian", "PeachMemory", "雪原の守護獣・翡翠が道を守っている"},
    {Guardian::Sarukichi, "Mountain", "Sarukichi", "SarukichiCompanion", "猿吉", "MountainMasterTalk", "summit",
     "MountainGuardian", "PeachPurify", "山岳の守護獣・猿吉が破邪の火を守っている"}
}};

class Guardians
{
public:
    bool Recruit(Guardian id) { return mJoined.insert(id).second; }
    bool Has(Guardian id) const { return mJoined.contains(id); }
    void Clear() { mJoined.clear(); }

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
};

} // namespace onitaiji
