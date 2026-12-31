#include "../Audio/CombatSound.h"
#include "FieldScene.h"
#include "KitCharacter/Definition/CharacterCatalog.h"
#include "KitStudio/AssetReferences.h"

namespace onitaiji {

void FieldScene::TrackBoss(toy::kit::Character& boss)
{
    mBossBody = boss.GetTargetHandle();
    mBossId = boss.DefinitionId();
    mMissingTime = 0.f;
}

bool FieldScene::IsBoss(const toy::kit::Event& event) const
{
    // 通知配信前に退場しても照合できるよう、ハンドルの個体IDを使う。
    return event.source.instanceId != 0 && event.source.instanceId == mBossBody.InstanceId() &&
           event.source.definitionId == mBossId;
}

bool FieldScene::BossHasLeft() const
{
    const auto* boss = mBossBody.Resolve();
    return !boss || boss->IsDespawned();
}

bool FieldScene::BossMissing(float dt)
{
    if (mBossBody.Resolve())
    {
        mMissingTime = 0.f;
        return false;
    }
    mMissingTime += dt;
    return mMissingTime >= 2.f;
}

void FieldScene::BindGuardian()
{
    for (const auto& guardian : kGuardians)
    {
        if (std::string_view(GetSceneID()) != guardian.region)
        {
            continue;
        }
        mGuardian = &guardian;
        const toy::kit::DefinitionFiles files(Paths(), toy::kit::DefinitionPaths::Characters);
        mGuardianModelScale = toy::kit::character::ReadCharacterAsset(Paths(), files.Require(guardian.enemy)).scale;
        ConnectSlot(toy::kit::Events::Scenario::Finished, [this](const toy::kit::Event& event)
        {
            // 行き先のイベントより先に届く会話終了通知で、見送りを含めて加入を確定する。
            if (mDefeated && !mGreetingSkipped && Phases().Current() == "MasterEvent"
                && std::get<std::string>(event.payload.at("eventID")) == mGuardian->scenario)
            {
                mProgress->Recruits().Recruit(mGuardian->id);
                SkipRecruitmentGreeting();
            }
        });
        OnEnemySpawned(guardian.enemy, [this](toy::kit::Character& boss)
        {
            TrackBoss(boss);
            switch (mGuardian->id)
            {
            case Guardian::Inumaru:
                sound::kBark.Play(GetApp());
                break;
            case Guardian::Hisui:
                sound::kBirdCry.Play(GetApp());
                break;
            case Guardian::Sarukichi:
                sound::kMonkeyCry.Play(GetApp());
                break;
            }
        });
        ConnectSlot(toy::kit::Events::Character::Died, [this](const toy::kit::Event& event)
        {
            if (Phases().Current() == "MidBoss" && IsBoss(event))
            {
                mDefeated = true;
            }
        });
        break;
    }
}

void FieldScene::SkipRecruitmentGreeting()
{
    if (mGreetingSkipped || !Dialogue() || !Dialogue()->Supports(mGuardian->scenario))
    {
        return;
    }
    // 初回の台本を残し、再会話の開始点だけをシーン内で切り替える。
    auto talk = GetScenario(mGuardian->scenario);
    if (talk.lines.contains(mGuardian->travel))
    {
        talk.start = mGuardian->travel;
        RegisterScenario(std::move(talk));
        mGreetingSkipped = true;
    }
}

void FieldScene::UpdateGuardian(float dt)
{
    // 死亡通知をまとめて受け取った後で判定し、相打ちは敗北を優先する。
    if (!mGuardian || mFinished || !mPlayer || mPlayer->IsDefeated() || Phases().Current() != "MidBoss")
    {
        return;
    }
    if (mDefeated)
    {
        mFinished = true;
        if (mProgress->Recruits().Has(mGuardian->id))
        {
            SkipRecruitmentGreeting();
        }
        EmitSignal("OniTaiji.GuardianDefeated");
    }
    else if (BossMissing(dt))
    {
        mFinished = true;
        ShowResult({.title = std::string(mGuardian->name) + "を配置できません", .retry = false, .titleScene = "Title"});
    }
}

} // namespace onitaiji
