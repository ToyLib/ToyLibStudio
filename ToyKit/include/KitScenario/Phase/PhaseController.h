#pragma once

#include "KitScenario/Phase/PhaseDesc.h"
#include <functional>
#include <set>
#include <utility>

namespace toy::kit {

struct PhaseSnapshot;
struct PhaseDecision;
class PhaseHistory;

struct ObjectiveProgress
{
    int current{};
    int required{};
    int spawned{};
    int lost{};
    float missingSeconds{};
    bool Complete() const { return required > 0 && current == required; }
};

class PhaseController
{
public:
    // 不正な定義は遷移前に例外で通知し、実行中のフェーズは保持する。
    void SetOnTransition(std::function<void(const std::string&, const std::string&)> callback) { onTransition = std::move(callback); }
    void SetProgressValue(const std::string& key, int value) { mProgress[key] = value; }
    void Start(PhaseDesc desc, std::string entry = {}, ProgressUpdateRules updates = {});
    std::optional<int> ProgressValue(const std::string& key) const;
    const PhaseDefinition* State() const { return mCurrent.empty() ? nullptr : &mDesc.phases.at(mCurrent); }
    const std::string& Current() const { return mCurrent; }
    PhaseType CurrentType() const
    {
        const auto* state = State();
        return state ? state->type : PhaseType::Gameplay;
    }
    const PhaseDesc& Desc() const { return mDesc; }
    std::optional<std::string> AdvanceScenario(float dt);
    bool HandleEvent(const Event& event, bool samePhase = true, PhaseDecision* decision = nullptr);
    PhaseSnapshot Inspect() const;

    const auto& Objectives() const { return mObjectives; }
    void UpdateObjectives(float dt);
    std::string MissingGroup(float graceSeconds) const;
    void ReportDespawn(std::uint64_t instance);
    void RegisterSpawn(const std::string& group, std::uint64_t instance, int slots);

private:
    std::map<std::string, ObjectiveProgress> mObjectives;
    struct Group
    {
        int slots{};
        int lost{};
        std::set<std::uint64_t> registered;
        std::set<std::uint64_t> living;
        std::vector<Event> deaths;
    };
    std::map<std::string, Group> mGroups;
    void RefreshGroups();
    void Transition(std::string next);
    std::optional<std::string> mPendingScenario;
    float mRemaining{};
    PhaseDesc mDesc;
    std::string mCurrent;
    std::function<void(const std::string&, const std::string&)> onTransition;
    ProgressUpdateRules mUpdates;
    void ApplyUpdates(const Event& event);
    std::map<std::string, int> mProgress;
    std::optional<int> ConditionValue(const ProgressCondition& condition) const;
    bool MeetsConditions(const PhaseTransition& route) const;
    std::vector<int> mCounts;
};

} // namespace toy::kit
