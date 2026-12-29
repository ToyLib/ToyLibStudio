#pragma once

#include "FieldScene.h"

namespace onitaiji {

class MountainScene final : public FieldScene
{
public:
    explicit MountainScene(std::shared_ptr<toy::kit::Inventory> items, std::shared_ptr<Guardians> guardians)
        : FieldScene("Mountain", std::move(items), std::move(guardians)) {}

    void Update(float dt) override
    {
        FieldScene::Update(dt);
        // 同一フレームに桃太郎も倒れた場合は GameFlow の敗北遷移を優先する。
        if (!mPlayer || mPlayer->IsDefeated() || mFinished || Phases().Current() != "MidBoss")
        {
            return;
        }
        if (mDefeated)
        {
            mFinished = true;
            EmitSignal("OniTaiji.SarukichiDefeated");
        }
        else if (!mBoss.Resolve())
        {
            mMissingTime += dt;
            if (mMissingTime >= 2.f)
            {
                mFinished = true;
                ShowResult({.title = "猿吉を配置できません", .retry = false, .titleScene = "Title"});
            }
        }
    }

private:
    void SpawnCharacters() override
    {
        using namespace toy::kit;
        FieldScene::SpawnCharacters();
        OnEnemySpawned("Sarukichi", [this](Character& boss)
        {
            mBoss = boss.GetTargetHandle();
        });
        ConnectSlot(Events::Character::Died, [this](const Event& event)
        {
            if (event.source.definitionId == "Sarukichi" && event.source.instanceId != 0 &&
                event.source.instanceId == mBoss.InstanceId())
            {
                mDefeated = true;
            }
        });
    }

    toy::kit::TargetHandle mBoss;
    float mMissingTime{};
    bool mDefeated{}, mFinished{};
};

} // namespace onitaiji
