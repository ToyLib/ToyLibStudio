#include "../Audio/CombatSound.h"
#include "FieldScene.h"
#include "Engine/Core/Application.h"
#include "Physics/PhysWorld.h"
#include "KitCharacter/Definition/CharacterCatalog.h"
#include "KitStudio/Asset/AssetReferences.h"

namespace onitaiji {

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
        // 師匠との会話へ直行した場合は、戦闘と登場音を再生しない。
        if (Phases().Current() != "MasterEvent")
        {
            mGuardianCut.WaitUntil([this]() { return mBossEncounter.Resolve() != nullptr; }).Do([this]()
            {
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
            }).WaitUntil([this]() { return mDefeated; }).Do([this]()
            {
                mFinished = true;
                if (mProgress->Recruits().Has(mGuardian->id))
                {
                    SkipRecruitmentGreeting();
                }
                EmitSignal("OniTaiji.GuardianDefeated");
            });
        }
        mGuardianCut.WaitUntil([this]() { return mGreetingFinished; }).Do([this]()
        {
            mProgress->Recruits().Recruit(mGuardian->id);
            SkipRecruitmentGreeting();
        });
        ConnectSlot(toy::kit::Events::Scenario::Finished, [this](const toy::kit::Event& event)
        {
            // 行き先のイベントより先に、見送りを含めて加入を確定する。
            if (mDefeated && !mGreetingSkipped && Phases().Current() == "MasterEvent"
                && std::get<std::string>(event.payload.at("eventID")) == mGuardian->scenario)
            {
                mGreetingFinished = true;
                mGuardianCut.Update(0.f, *GetApp()->GetCameraManager(), mGuardianView);
            }
        });
        OnEnemySpawned(guardian.enemy, [this](toy::kit::Character& boss)
        {
            mBossEncounter.Track(boss);
            mGuardianCut.Update(0.f, *GetApp()->GetCameraManager(), mGuardianView);
        });
        ConnectSlot(toy::kit::Events::Character::Died, [this](const toy::kit::Event& event)
        {
            if (Phases().Current() == "MidBoss" && mBossEncounter.Matches(event.source))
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
    // 雪原の地形を抜けると下層の平面に着地してしまう。段差補正の範囲外だけ地表に戻す。
    if (mGuardian->id == Guardian::Hisui && !mDefeated)
    {
        auto* bird = mBossEncounter.Resolve();
        if (bird && bird->Gravity() && !bird->IsDefeated())
        {
            auto position = bird->GetPosition();
            toy::GroundHit surface;
            if (GetApp()->GetPhysWorld()->Terrain().HighestAt(position, surface)
                && position.y < surface.y - bird->Gravity()->GetMaxStepUp())
            {
                position.y = surface.y;
                bird->SetPosition(position);
            }
        }
    }
    mGuardianCut.Update(dt, *GetApp()->GetCameraManager(), mGuardianView);
    if (!mDefeated && mBossEncounter.MissingFor(dt, 2.f))
    {
        mFinished = true;
        ShowResult({.title = std::string(mGuardian->name) + "を配置できません", .retry = false, .titleScene = "Title"});
    }
}

} // namespace onitaiji
