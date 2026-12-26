#pragma once

#include "KitPhase/PhaseDesc.h"
#include <functional>
#include <utility>

namespace toy::kit {

class PhaseController
{
public:
    // 不正な定義は遷移前に例外で通知し、実行中のフェーズは保持する。
    void SetOnTransition(std::function<void(const std::string&, const std::string&)> callback) { onTransition = std::move(callback); }
    void Start(PhaseDesc desc, std::string entry = {});
    const PhaseDefinition* State() const { return mCurrent.empty() ? nullptr : &mDesc.phases.at(mCurrent); }
    const std::string& Current() const { return mCurrent; }
    const PhaseDesc& Desc() const { return mDesc; }
    std::optional<std::string> AdvanceScenario(float dt);
    bool HandleEvent(const Event& event);

private:
    void Transition(std::string next);
    std::optional<std::string> mPendingScenario;
    float mRemaining = 0.f;
    PhaseDesc mDesc;
    std::string mCurrent;
    std::function<void(const std::string&, const std::string&)> onTransition;
    std::vector<int> mCounts;
};

} // namespace toy::kit
