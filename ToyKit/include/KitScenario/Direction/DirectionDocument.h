#pragma once

#include "KitCore/Project/DefinitionPaths.h"
#include <array>
#include <map>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace toy::kit
{
struct SceneLayoutDesc;
struct PhaseDesc;

// 並列演出は同じカット内のキューを参照し、秒数を重複して持たない。
struct ParallelDesc
{
    std::string begin;
    std::string end;
    std::string target;
    bool operator==(const ParallelDesc&) const = default;
};

// 追従時の eye はワールド座標、target は配置からの相対座標。
struct TrackingDesc
{
    std::string subject;
    std::string destination;
    bool travelEye{};
    float leadZ{};
    float bobHeight{};
    float angularSpeed{};
    bool operator==(const TrackingDesc&) const = default;
};

struct ShotDesc
{
    std::array<float, 3> eye{0.f, 1.f, 5.f};
    std::array<float, 3> target{};
    float blend{.5f};
    float duration{2.f};
    std::optional<TrackingDesc> tracking;
    bool operator==(const ShotDesc&) const = default;
};

struct CutInteractionRule
{
    std::size_t shot{};
    int count{1};
    std::string next;
    bool operator==(const CutInteractionRule&) const = default;
};

// ゲームの台本が要求する構造と時間の制約。0 件はショット数可変。
struct CutRules
{
    std::size_t shotCount{};
    std::vector<std::string> required;
    std::vector<std::string> order;
    std::map<std::string, float> minTail;
    bool requireOrigin{};
    bool requireCaptions{};
    bool basePreviewOnly{};
    std::vector<std::string> objectTracks;
    std::vector<std::string> npcTracks;
    std::vector<std::string> companionTracks;
    std::vector<std::string> playerTracks;
    std::map<std::string, std::string> sameTarget;
    std::vector<std::size_t> npcShots;
    std::vector<std::size_t> objectShots;
    std::vector<std::size_t> movingShots;
    std::vector<std::string> captions;
    std::string leadInCue;
    std::map<std::string, std::string> trackOrder;
    std::map<std::string, std::array<std::string, 2>> gapCues;
    std::map<std::string, std::size_t> subjectTypes;
    std::map<std::string, std::size_t> presentIn;
    std::map<std::string, CutInteractionRule> interactIn;
    std::string dialoguePhase;
    std::vector<std::size_t> fixedBlends;
    bool operator==(const CutRules&) const = default;
};

struct CutDesc
{
    std::vector<ShotDesc> shots;
    std::map<std::string, float> cues;
    std::string origin;
    std::map<std::string, ParallelDesc> parallel;
    CutRules rules;
    std::vector<std::string> captionLines;
    std::size_t CaptionIndex(float elapsed) const;
    const std::string& CaptionAt(float elapsed) const;
    float LeadIn() const;
    float Duration() const;
    float Time(const std::string& name) const;
    std::pair<float, float> Interval(const std::string& name) const;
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
    enum class LoadMode { Runtime, Edit };
    DirectionDocument(const DefinitionPaths& paths, const std::string& scene, LoadMode mode = LoadMode::Runtime);
    const DirectionDesc& Baseline() const { return mBaseline; }
    bool Exists() const { return !mSource.empty(); }
    bool ChangedOnDisk() const;
    static void Validate(const DirectionDesc& data, const SceneLayoutDesc* layout = nullptr);
    static void ValidatePhases(const DirectionDesc& data, const PhaseDesc& phases);
    // 下書きが指定されていない参照先は保存済みデータで検証する。
    void ValidateReferences(const DirectionDesc& data, const SceneLayoutDesc* layoutDraft = nullptr,
                            const PhaseDesc* phaseDraft = nullptr) const;
    void Save(const DirectionDesc& data);

private:
    mutable std::string mPhaseSource;
    mutable std::shared_ptr<const PhaseDesc> mCachedPhases;
    std::filesystem::path mFile;
    std::filesystem::path mLayout;
    std::string mSource;
    DirectionDesc mBaseline;
};
}
