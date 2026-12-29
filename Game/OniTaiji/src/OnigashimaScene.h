#pragma once

#include "FieldScene.h"

namespace onitaiji {

class OnigashimaScene final : public FieldScene
{
public:
    OnigashimaScene(std::shared_ptr<toy::kit::Inventory> items, std::shared_ptr<Guardians> guardians)
        : FieldScene("Onigashima", std::move(items), std::move(guardians)) {}

    void Update(float dt) override;

private:
    void OpenGate();

    void OnCharactersPlaced() override;

    void DefineUI() override;

    void SpawnCharacters() override;

    toy::kit::TargetHandle mMaster;
    std::optional<toy::kit::Inventory> mSnapshot;
    int mHp{}, mMaxHp{};
    float mDelay{};
    bool mGateOpen{}, mLost{}, mWon{}, mAnnounced{}, mFinished{};
};

} // namespace onitaiji
