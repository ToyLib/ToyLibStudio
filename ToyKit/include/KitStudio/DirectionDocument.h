#pragma once

#include "KitCore/DefinitionPaths.h"
#include <array>
#include <map>
#include <vector>

namespace toy::kit
{
struct ShotDesc
{
    std::array<float, 3> eye{0.f, 1.f, 5.f};
    std::array<float, 3> target{};
    float blend{.5f};
    float duration{2.f};
    bool operator==(const ShotDesc&) const = default;
};

struct CutDesc
{
    std::vector<ShotDesc> shots;
    std::map<std::string, float> cues;
    float Duration() const;
    bool operator==(const CutDesc&) const = default;
};

struct BattleDesc
{
    int transitionPercent{50};
    int TransitionHP(int maxHp) const;
    bool operator==(const BattleDesc&) const = default;
};

struct DirectionDesc
{
    std::map<std::string, CutDesc> cuts;
    std::map<std::string, BattleDesc> battles;
    bool operator==(const DirectionDesc&) const = default;
};

class DirectionDocument
{
public:
    DirectionDocument(const DefinitionPaths& paths, const std::string& scene);
    const DirectionDesc& Baseline() const { return mBaseline; }
    bool Exists() const { return !mSource.empty(); }
    bool ChangedOnDisk() const;
    static void Validate(const DirectionDesc& data);
    void Save(const DirectionDesc& data);

private:
    std::filesystem::path mFile;
    std::string mSource;
    DirectionDesc mBaseline;
};
}
