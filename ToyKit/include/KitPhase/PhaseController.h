#pragma once

#include "KitPhase/PhaseDesc.h"

namespace toy::kit {

class PhaseController
{
public:
    // 不正な定義は遷移前に例外で通知し、実行中のフェーズは保持する。
    void Start(PhaseDocument document);
    const PhaseDefinition* State() const { return mCurrent.empty() ? nullptr : &mDocument.phases.at(mCurrent); }
    const std::string& Current() const { return mCurrent; }
    const PhaseDocument& Document() const { return mDocument; }
    bool EmitSignal(const std::string& signal);
    void EnemyDefeated();

private:
    void Transition(std::string next);
    PhaseDocument mDocument;
    std::string mCurrent;
    int mDefeated = 0;
};

} // namespace toy::kit
