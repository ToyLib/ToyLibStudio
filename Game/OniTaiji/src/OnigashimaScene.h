#pragma once

#include "FieldScene.h"

namespace onitaiji {

class OnigashimaScene final : public FieldScene
{
public:
    OnigashimaScene(std::shared_ptr<toy::kit::Inventory> items, std::shared_ptr<StoryProgress> progress)
        : FieldScene("Onigashima", std::move(items), std::move(progress)) {}

    void Update(float dt) override;

private:
    void OpenGate();
    void AssembleAtGate(bool outsideOnly);

    void OnCharactersPlaced() override;

    void DefineUI() override;

    void SpawnCharacters() override;

    toy::kit::TargetHandle mMaster;
    int mHp{}, mMaxHp{};
    float mDelay{};
    bool mGateOpen{}, mWon{}, mAnnounced{}, mFinished{};
};

} // namespace onitaiji
