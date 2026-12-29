#pragma once

#include "FieldScene.h"
#include "KitUI/HUD/HudWidgets.h"

namespace onitaiji {

class OnigashimaScene final : public FieldScene
{
public:
    OnigashimaScene(std::shared_ptr<toy::kit::Inventory> items, std::shared_ptr<Guardians> guardians, bool retry)
        : FieldScene("Onigashima", std::move(items), std::move(guardians)), mRetry(retry) {}

    void Update(float dt) override
    {
        FieldScene::Update(dt);
        if (mFinished || !mPlayer)
        {
            return;
        }
        if (mRetry)
        {
            // 配置完了後の初回更新で、仲間も門前に移す。
            mRetry = false;
            const auto party = PartyMembers();
            for (size_t i = 1; i < party.size(); ++i)
            {
                Vector3 gate((static_cast<float>(i) - 2.f) * 3.f, 0, 13);
                if (auto* ally = party[i].Resolve(); ally && SnapToTop(gate))
                {
                    ally->SetPosition(gate);
                }
            }
        }
        // 前の配信で集まった死亡通知をまとめて判定する。相打ちは敗北。
        if (mLost)
        {
            if (mSnapshot)
            {
                *bag = *mSnapshot;
            }
            mFinished = true;
            ShowResult({.title = "敗北", .titleScene = "Title"});
            return;
        }
        if (Phases().Current() == "Victory")
        {
            mFinished = true;
            if (!Dialogue() || !Dialogue()->Play("OniVictory", {"Momotaro", mPlayer->GetTargetHandle()},
                                                  {"Master", mMaster}))
            {
                ShowResult({.title = "鬼退治達成", .retry = false, .titleScene = "Title"});
            }
            return;
        }
        if (Phases().Current() != "Duel")
        {
            return;
        }
        if (mWon)
        {
            mDelay += dt;
            if (!mAnnounced && mDelay >= 1.5f)
            {
                mAnnounced = true;
                EmitSignal("OniTaiji.BossDefeated");
            }
        }
        else if (!mBoss.Resolve())
        {
            mDelay += dt;
            if (mDelay >= 2.0f)
            {
                mFinished = true;
                ShowResult({.title = "羅刹丸を配置できません", .retry = false, .titleScene = "Title"});
            }
        }
    }

private:
    void DefineUI() override
    {
        FieldScene::DefineUI();
        Hud().BindGauge("BossHP", [this](toy::kit::HudGauge& gauge, const Vector3&)
        {
            gauge.SetRatio(mMaxHp > 0 ? float(mHp) / mMaxHp : 0.f);
            for (const auto& member : PartyMembers())
            {
                const auto* body = dynamic_cast<const toy::kit::Character*>(member.Resolve());
                if (body && body->GetInt("OniTaiji.LeapTarget").value_or(0))
                {
                    gauge.SetText("羅刹丸　跳び込み！　" + MemberName(*body) + "の足元から離れろ");
                    return;
                }
            }
            gauge.SetText("羅刹丸  " + std::to_string(mHp) + " / " + std::to_string(mMaxHp));
        });
        Hud().ShowGaugeWhen("BossHP", [this] { return mMaxHp > 0 && !mWon && !mFinished; });
    }

    void SpawnCharacters() override
    {
        using namespace toy::kit;
        FieldScene::SpawnCharacters();
        if (!mPlayer)
        {
            return;
        }
        if (mRetry)
        {
            Vector3 gate(0, 0, 11);
            if (SnapToTop(gate))
            {
                mPlayer->SetPosition(gate);
            }
        }
        OnNPCSpawned("Master", [this](Prefab& npc) { mMaster = npc.GetTargetHandle(); });
        OnEnemySpawned("Rasetsumaru", [this](Character& boss)
        {
            if (const auto status = boss.GetStatus())
            {
                mBoss = boss.GetTargetHandle();
                mHp = status->hp;
                mMaxHp = status->maxHp;
                mSnapshot = *bag;
                mDelay = 0.f;
            }
        });
        ConnectSlot(Events::Status::HPChanged, [this](const Event& event)
        {
            if (IsBoss(event))
            {
                mHp = static_cast<int>(std::get<std::int64_t>(event.payload.at("currentHp")));
            }
        });
        ConnectSlot(Events::Character::Died, [this, hero = mPlayer->GetTargetHandle().InstanceId()](const Event& event)
        {
            mLost |= event.source.instanceId == hero;
            mWon |= IsBoss(event);
        });
    }

    bool IsBoss(const toy::kit::Event& event) const
    {
        return mMaxHp > 0 && event.source.definitionId == "Rasetsumaru" &&
               event.source.instanceId == mBoss.InstanceId();
    }

    toy::kit::TargetHandle mBoss, mMaster;
    std::optional<toy::kit::Inventory> mSnapshot;
    int mHp{}, mMaxHp{};
    float mDelay{};
    bool mRetry{}, mLost{}, mWon{}, mAnnounced{}, mFinished{};
};

} // namespace onitaiji
