#include "VillageScene.h"
#include "../Audio/EventSound.h"
#include "Camera/CameraManager.h"
#include "Asset/AssetManager.h"
#include "Graphics/Sprite/SpriteComponent.h"
#include "ToyLib.h"
#include "Engine/Core/Application.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "KitGameplay/MovementUtil.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace onitaiji
{
namespace
{
float Ease(float t)
{
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}
}

void VillageScene::SetCurtain(float alpha, Vector3 color)
{
    if (!mCurtain)
    {
        mCurtain = CreateActor<toy::Actor>()->CreateComponent<toy::SpriteComponent>(190);
        mCurtain->SetTexture(GetApp()->GetAssetManager()->GetWhite1x1Texture());
        mCurtain->SetIsTopLeft(false);
    }
    const auto root = toy::GetUIRootRect(GetApp()->GetRenderer());
    const auto center = root.GetPoint(toy::UIAnchor::Center);
    mCurtain->GetOwner()->SetPosition(Vector3(center.x, center.y, 0));
    mCurtain->SetScale(root.size.x, root.size.y);
    mCurtain->SetColor(color);
    mCurtain->SetAlpha(alpha);
    mCurtain->SetVisible(alpha > 0.f);
}

std::string VillageScene::FinaleLine() const
{
    const float time = mReturnCut.Elapsed();
    if (mReturnCut.Phase() == "VillageReturnFinalHorns")
    {
        if (time < 1.8f)
        {
            return {};
        }
        if (time < 4.5f)
        {
            return "お爺さん「……鬼の子じゃ。」";
        }
        if (time < 8.f)
        {
            return "お婆さん「まあ……なんて小さな角だこと。」";
        }
        if (time < 11.f)
        {
            return "桃太郎「……鬼の、子……。」";
        }
    }
    if (mReturnCut.Phase() == "VillageReturnFinalChoice")
    {
        return time < mDirection.cuts.at("FinalChoice").Duration() ? "おぎゃあ……おぎゃあ……" : "［" + ButtonLabel(toy::Button::A) + "］抱きしめる";
    }
    if (mReturnCut.Phase() == "VillageReturnFinalEmbrace")
    {
        if (time < 0.6f)
        {
            return {};
        }
        if (time < 3.4f)
        {
            return "桃太郎「……怖くないよ。」";
        }
        if (time < 6.8f)
        {
            return "桃太郎「ぼくが、守ってあげるからね。」";
        }
    }
    if (mReturnCut.Phase() == "VillageReturnFinalMemory")
    {
        if (time < 2.5f)
        {
            return {};
        }
        if (time < 7.2f)
        {
            return "羅刹丸「小さな指で、わしの角をぎゅっと握って、ちっとも離してくれん赤ん坊のことだ。」";
        }
        if (time < 10.7f)
        {
            return "羅刹丸「……もう少し、抱いていたかった。」";
        }
        if (time < 12.7f)
        {
            return {};
        }
        if (time < 16.4f)
        {
            return "桃太郎「……今度は、ぼくの番だね。」";
        }
    }
    if (mReturnCut.Phase() == "VillageReturnFinalTeacher")
    {
        if (time < 3.6f)
        {
            return {};
        }
        if (time < 6.2f)
        {
            return "師匠「……そうか。」";
        }
        if (time < 9.2f)
        {
            return "師匠「帰ってきたか……。」";
        }
        if (time < 13.3f)
        {
            return "桃太郎「師匠。この子にも、剣を教えるの？」";
        }
        if (time < 16.2f)
        {
            return "師匠「……さて、どうじゃろうな。」";
        }
        if (time < 20.4f)
        {
            return "師匠「まずは、転んだときの起き上がり方からじゃ。」";
        }
    }
    if (mReturnCut.Phase() == "VillageReturnFinalName")
    {
        if (time < 3.9f)
        {
            return "お婆さん「それで、この子の名前はどうするんだい？」";
        }
        if (time < 8.2f)
        {
            return "お爺さん「桃から生まれたんじゃ。桃太郎でどうじゃ？」";
        }
        if (time < 11.1f)
        {
            return "桃太郎「それ、ぼくの名前だよ！」";
        }
        if (time < 13.4f)
        {
            return {};
        }
        if (time < 16.2f)
        {
            return "桃太郎「……そうだなあ。」";
        }
        if (time < 19.0f)
        {
            return "桃太郎「きみの名前は――」";
        }
    }
    if (mReturnCut.Phase() == "VillageReturnFinalSpring")
    {
        if (time < 3.2f)
        {
            return "数年後　　春";
        }
        if (time < 7.8f)
        {
            return "鬼の子「桃太郎兄ちゃん！　今日もお稽古しよう！」";
        }
        if (time < 11.4f)
        {
            return "桃太郎「よーし。じゃあ、まずは何からだっけ？」";
        }
        if (time < 15.1f)
        {
            return "鬼の子「転んだときの、起き上がり方！」";
        }
        if (time < 18.4f)
        {
            return "犬丸「ぼくも、まぜてー！」";
        }
        if (time < 23.4f)
        {
            return {};
        }
        if (time < 27.8f)
        {
            return "お婆さん「みんな、きびだんごができたよ！」";
        }
    }
    return {};
}

void VillageScene::UpdateFinale(float dt)
{
    const auto& phase = Phases().Current();
    const bool entered = mReturnCut.BeginPhase(Phases().Current());
    auto* baby = PlacedActor("SwaddledBaby").Resolve();
    auto* horns = PlacedActor("LittleHorns").Resolve();
    if (entered)
    {
        PlacedActor("CarriedPeach").Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(false);
        baby->GetComponent<toy::MeshComponent>()->SetVisible(true);
        horns->GetComponent<toy::MeshComponent>()->SetVisible(true);
    }
    const bool reveal = phase == "VillageReturnFinalHorns";
    const bool crying = phase == "VillageReturnFinalChoice";
    const bool embracing = phase == "VillageReturnFinalEmbrace";
    const bool memory = phase == "VillageReturnFinalMemory";
    const bool teacher = phase == "VillageReturnFinalTeacher";
    const bool name = phase == "VillageReturnFinalName";
    const bool credits = phase == "VillageReturnFinalCredits";
    const Vector3 inset(0, 10, 3);
    auto* master = PlacedPrefab("ReturningMaster").Resolve();
    if ((teacher || name) && !master)
    {
        RequestChange("Title");
        return;
    }
    if (entered)
    {
        if (credits)
        {
            BeginCredits();
        }
        else if (memory)
        {
            auto* hand = PlacedActor("GentleHand").Resolve();
            auto* fingers = PlacedActor("LittleFingers").Resolve();
            hand->SetPosition(inset);
            hand->SetRotation(Quaternion(Vector3::UnitY, Math::Pi));
            hand->GetComponent<toy::MeshComponent>()->SetVisible(true);
            fingers->GetComponent<toy::MeshComponent>()->SetVisible(true);
            AppendReturnShots({
                {"MemoryIn", [this]()
                {
                    toy::PostEffectDesc effect{};
                    effect.stage0 = {.type = toy::PostEffectType::Sepia, .intensity = .8f};
                    GetPostEffect().SetPostEffectOverride(effect);
                    sound::kMemoryEnter.Play(GetApp());
                }},
                {"MemoryOut", [this, hand, fingers]()
                {
                    GetPostEffect().SetPostEffectOverride(std::nullopt);
                    sound::kMemoryExit.Play(GetApp());
                    hand->GetComponent<toy::MeshComponent>()->SetVisible(false);
                    fingers->GetComponent<toy::MeshComponent>()->SetVisible(false);
                }},
                {"TearEnd", [this]()
                {
                    PlacedActor("TearDrop").Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(false);
                }}
            });
        }
        else if (teacher)
        {
            master->PlayAnimation(mTeacherWalk);
            AppendReturnShots({{"Stop", [this, master]()
            {
                master->CrossFadeAnimation(mTeacherIdle, .25f);
            }}});
        }
        else
        {
            AppendReturnShots();
            if (crying)
            {
                // 抱きしめる入力まで泣き続ける。フェーズを進めるのは VillageInput だけ。
                mReturnCut.Wait(std::numeric_limits<float>::max());
            }
        }
    }
    const bool finished = mReturnCut.Update(dt, *GetApp()->GetCameraManager(), mDeparture.mView);
    const float time = mReturnCut.Elapsed();
    const float peek = reveal ? Ease((time - .45f) / 1.1f) : 1.f;
    const auto center = Vector3(0, 1.67f, 3.76f);
    const float hug = reveal || crying ? 0.f : (embracing ? Ease(time / 1.6f) : 1.f);
    const float sway = crying ? .055f * std::sin(time * 13.f) : .025f * hug * std::sin(time * 2.f);
    const auto tilt = Quaternion(Vector3::UnitZ, -.53f + peek * .17f - .45f * hug + sway);
    const auto rotation = Quaternion::Concatenate(Quaternion(Vector3::UnitY, Math::Pi), tilt);
    const auto position = center + Vector3(-.06f, .125f, -.23f) * hug +
                          Vector3(0, .009f * std::sin(time * 3.f), 0);
    baby->SetPosition(position);
    baby->SetRotation(rotation);
    baby->SetScale(1.1f);
    horns->SetPosition(position + Vector3::Transform(Vector3(0, -.13f * (1.f - peek), .11f * hug), tilt));
    horns->SetRotation(Quaternion::Concatenate(Quaternion(Vector3::UnitX, .32f), rotation));
    horns->SetScale(1.1f);
    if (memory)
    {
        auto* fingers = PlacedActor("LittleFingers").Resolve();
        const float grip = Ease((time - .45f) / 1.1f);
        fingers->SetPosition(inset + Vector3(.049f, .062f, .024f) * (1.f - grip));
        fingers->SetRotation(Quaternion::Concatenate(Quaternion(Vector3::UnitY, Math::Pi),
                                                     Quaternion(Vector3::UnitZ, .54f * (1.f - grip))));
        if (time >= 11.f && time < 12.5f)
        {
            auto* tear = PlacedActor("TearDrop").Resolve();
            const float t = (time - 11.f) / 1.5f;
            tear->GetComponent<toy::MeshComponent>()->SetVisible(true);
            tear->SetPosition(Vector3(.17f, 2.34f - .65f * t * t, 3.59f + .13f * t));
        }
    }
    if (hug == 1.f && !embracing && (!memory || time >= 15.f))
    {
        auto* petal = PlacedActor(SupperPetalId()).Resolve();
        const float fall = memory ? 1.f - Ease((time - 15.f) / 3.4f) : 0.f;
        petal->GetComponent<toy::MeshComponent>()->SetVisible(true);
        petal->SetScale(.32f);
        petal->SetPosition(position + Vector3(.223f, .173f, .215f) +
                           Vector3(.36f * std::sin(fall * 8.f), 1.25f * fall, .1f * fall));
        petal->SetRotation(Quaternion::Concatenate(Quaternion(Vector3::UnitX, 1.2f + 5.f * fall),
                                                  Quaternion(Vector3::UnitZ, .65f + 6.f * fall)));
    }
    if (teacher || (name && entered))
    {
        const float walk = teacher ? std::min(1.f, time / mDirection.cuts.at("FinalTeacher").cues.at("Stop")) : 1.f;
        master->SetPosition(Vector3::Lerp(Vector3(-6, 0, 1), Vector3(-1.85f, 0, 3), walk));
        toy::kit::FaceTowardPointXZ(*master, position);
    }
    if (name)
    {
        SetCurtain(Ease((time - 17.4f) / 2.15f), Vector3::One);
    }
    if (finished && !crying)
    {
        static const std::map<std::string, std::string> kSignals{
            {"VillageReturnFinalHorns", "OniTaiji.HearInfant"},
            {"VillageReturnFinalEmbrace", "OniTaiji.RememberFriend"},
            {"VillageReturnFinalMemory", "OniTaiji.TeacherReturns"},
            {"VillageReturnFinalTeacher", "OniTaiji.ChooseName"},
            {"VillageReturnFinalName", "OniTaiji.RollCredits"},
            {"VillageReturnFinalCredits", "OniTaiji.YearsLater"}
        };
        EmitSignal(kSignals.at(phase));
    }
}
} // namespace onitaiji
