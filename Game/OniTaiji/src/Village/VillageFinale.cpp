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
    const auto ui = GetApp()->GetRenderer()->GetUIScaleInfo();
    mCurtain->GetOwner()->SetPosition(Vector3(ui.virtualW * .5f, ui.virtualH * .5f, 0));
    if (ui.scale > 0.f)
    {
        mCurtain->SetScale(ui.screenW / ui.scale, ui.screenH / ui.scale);
    }
    mCurtain->SetColor(color);
    mCurtain->SetAlpha(alpha);
    mCurtain->SetVisible(alpha > 0.f);
}

std::string VillageScene::FinaleLine() const
{
    if (mFinalPhase == "VillageReturnFinalHorns")
    {
        if (mFinalTime < 1.8f)
        {
            return {};
        }
        if (mFinalTime < 4.5f)
        {
            return "お爺さん「……鬼の子じゃ。」";
        }
        if (mFinalTime < 8.f)
        {
            return "お婆さん「まあ……なんて小さな角だこと。」";
        }
        if (mFinalTime < 11.f)
        {
            return "桃太郎「……鬼の、子……。」";
        }
    }
    if (mFinalPhase == "VillageReturnFinalChoice")
    {
        return mFinalTime < 1.5f ? "おぎゃあ……おぎゃあ……" : "［" + ButtonLabel(toy::Button::A) + "］抱きしめる";
    }
    if (mFinalPhase == "VillageReturnFinalEmbrace")
    {
        if (mFinalTime < 0.6f)
        {
            return {};
        }
        if (mFinalTime < 3.4f)
        {
            return "桃太郎「……怖くないよ。」";
        }
        if (mFinalTime < 6.8f)
        {
            return "桃太郎「ぼくが、守ってあげるからね。」";
        }
    }
    if (mFinalPhase == "VillageReturnFinalMemory")
    {
        if (mFinalTime < 2.5f)
        {
            return {};
        }
        if (mFinalTime < 7.2f)
        {
            return "羅刹丸「小さな指で、わしの角をぎゅっと握って、ちっとも離してくれん赤ん坊のことだ。」";
        }
        if (mFinalTime < 10.7f)
        {
            return "羅刹丸「……もう少し、抱いていたかった。」";
        }
        if (mFinalTime < 12.7f)
        {
            return {};
        }
        if (mFinalTime < 16.4f)
        {
            return "桃太郎「……今度は、ぼくの番だね。」";
        }
    }
    if (mFinalPhase == "VillageReturnFinalTeacher")
    {
        if (mFinalTime < 3.6f)
        {
            return {};
        }
        if (mFinalTime < 6.2f)
        {
            return "師匠「……そうか。」";
        }
        if (mFinalTime < 9.2f)
        {
            return "師匠「帰ってきたか……。」";
        }
        if (mFinalTime < 13.3f)
        {
            return "桃太郎「師匠。この子にも、剣を教えるの？」";
        }
        if (mFinalTime < 16.2f)
        {
            return "師匠「……さて、どうじゃろうな。」";
        }
        if (mFinalTime < 20.4f)
        {
            return "師匠「まずは、転んだときの起き上がり方からじゃ。」";
        }
    }
    if (mFinalPhase == "VillageReturnFinalName")
    {
        if (mFinalTime < 3.9f)
        {
            return "お婆さん「それで、この子の名前はどうするんだい？」";
        }
        if (mFinalTime < 8.2f)
        {
            return "お爺さん「桃から生まれたんじゃ。桃太郎でどうじゃ？」";
        }
        if (mFinalTime < 11.1f)
        {
            return "桃太郎「それ、ぼくの名前だよ！」";
        }
        if (mFinalTime < 13.4f)
        {
            return {};
        }
        if (mFinalTime < 16.2f)
        {
            return "桃太郎「……そうだなあ。」";
        }
        if (mFinalTime < 19.0f)
        {
            return "桃太郎「きみの名前は――」";
        }
    }
    if (mFinalPhase == "VillageReturnFinalSpring")
    {
        if (mFinalTime < 3.2f)
        {
            return "数年後　　春";
        }
        if (mFinalTime < 7.8f)
        {
            return "鬼の子「桃太郎兄ちゃん！　今日もお稽古しよう！」";
        }
        if (mFinalTime < 11.4f)
        {
            return "桃太郎「よーし。じゃあ、まずは何からだっけ？」";
        }
        if (mFinalTime < 15.1f)
        {
            return "鬼の子「転んだときの、起き上がり方！」";
        }
        if (mFinalTime < 18.4f)
        {
            return "犬丸「ぼくも、まぜてー！」";
        }
        if (mFinalTime < 23.4f)
        {
            return {};
        }
        if (mFinalTime < 27.8f)
        {
            return "お婆さん「みんな、きびだんごができたよ！」";
        }
    }
    return {};
}

void VillageScene::UpdateFinale(float dt)
{
    const auto& phase = Phases().Current();
    const bool entered = phase != mFinalPhase;
    if (entered)
    {
        mFinalPhase = phase;
        mFinalTime = 0.f;
    }
    const float before = mFinalTime;
    mFinalTime += dt;
    const auto crossed = [&](float time) { return before < time && mFinalTime >= time; };
    const auto shot = [&](Vector3 eye, Vector3 target, float seconds)
    {
        GetApp()->GetCameraManager()->RetargetTemporaryView(mDeparture.mView, eye, target, seconds);
    };
    auto* baby = PlacedActor("SwaddledBaby").Resolve();
    auto* horns = PlacedActor("LittleHorns").Resolve();
    if (entered)
    {
        PlacedActor("CarriedPeach").Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(false);
        baby->GetComponent<toy::MeshComponent>()->SetVisible(true);
        horns->GetComponent<toy::MeshComponent>()->SetVisible(true);
    }
    const bool reveal = phase == "VillageReturnFinalHorns";
    const float peek = reveal ? Ease((mFinalTime - .45f) / 1.1f) : 1.f;
    const auto center = Vector3(0, 1.67f, 3.76f);
    const bool crying = phase == "VillageReturnFinalChoice";
    const bool embracing = phase == "VillageReturnFinalEmbrace";
    const float hug = reveal || crying ? 0.f : (embracing ? Ease(mFinalTime / 1.6f) : 1.f);
    const float sway = crying ? .055f * std::sin(mFinalTime * 13.f) : .025f * hug * std::sin(mFinalTime * 2.f);
    const auto tilt = Quaternion(Vector3::UnitZ, -.53f + peek * .17f - .45f * hug + sway);
    const auto rotation = Quaternion::Concatenate(Quaternion(Vector3::UnitY, Math::Pi), tilt);
    const auto position = center + Vector3(-.06f, .125f, -.23f) * hug +
                          Vector3(0, .009f * std::sin(mFinalTime * 3.f), 0);
    baby->SetPosition(position);
    baby->SetRotation(rotation);
    baby->SetScale(1.1f);
    horns->SetPosition(position + Vector3::Transform(Vector3(0, -.13f * (1.f - peek), .11f * hug), tilt));
    horns->SetRotation(Quaternion::Concatenate(Quaternion(Vector3::UnitX, .32f), rotation));
    horns->SetScale(1.1f);
    if (reveal)
    {
        if (entered)
        {
            shot(center + Vector3(0, .44f, 1.32f), center + Vector3(0, .18f, 0), 0.f);
        }
        if (crossed(4.5f))
        {
            shot(Vector3(-2.3f, 2.65f, 2.35f), Vector3(.8f, 2.17f, 5), 0.f);
        }
        if (crossed(8.f))
        {
            shot(Vector3(0, 2.4f, 5.1f), Vector3(0, 2.18f, 3), 0.f);
        }
    }
    if (reveal && crossed(12.f))
    {
        EmitSignal("OniTaiji.HearInfant");
    }
    if (crying && entered)
    {
        shot(Vector3(0, 2.24f, 5.62f), Vector3(0, 2.08f, 3.55f), 0.f);
    }
    if (embracing && entered)
    {
        shot(Vector3(-1.85f, 2.45f, 4.28f), Vector3(0, 2.06f, 3.42f), 1.6f);
    }
    if (embracing && crossed(7.5f))
    {
        EmitSignal("OniTaiji.RememberFriend");
    }
    if (phase == "VillageReturnFinalMemory")
    {
        // 寄りのカットは本体と重ならない位置に手元を組んで映す。
        const Vector3 inset(0, 10, 3);
        auto* hand = PlacedActor("GentleHand").Resolve();
        auto* fingers = PlacedActor("LittleFingers").Resolve();
        if (entered)
        {
            hand->SetPosition(inset);
            hand->SetRotation(Quaternion(Vector3::UnitY, Math::Pi));
            hand->GetComponent<toy::MeshComponent>()->SetVisible(true);
            fingers->GetComponent<toy::MeshComponent>()->SetVisible(true);
            shot(inset + Vector3(0, .19f, .66f), inset, 0.f);
        }
        const float grip = Ease((mFinalTime - .45f) / 1.1f);
        fingers->SetPosition(inset + Vector3(.049f, .062f, .024f) * (1.f - grip));
        fingers->SetRotation(Quaternion::Concatenate(Quaternion(Vector3::UnitY, Math::Pi),
                                                     Quaternion(Vector3::UnitZ, .54f * (1.f - grip))));
        if (crossed(2.5f))
        {
            toy::PostEffectDesc memory{};
            memory.stage0 = {.type = toy::PostEffectType::Sepia, .intensity = .8f};
            GetPostEffect().SetPostEffectOverride(memory);
            sound::kMemoryEnter.Play(GetApp());
        }
        if (crossed(10.7f))
        {
            GetPostEffect().SetPostEffectOverride(std::nullopt);
            sound::kMemoryExit.Play(GetApp());
            hand->GetComponent<toy::MeshComponent>()->SetVisible(false);
            fingers->GetComponent<toy::MeshComponent>()->SetVisible(false);
            shot(Vector3(0, 2.35f, 4.92f), Vector3(0, 2.26f, 3.35f), 0.f);
        }
        if (mFinalTime >= 11.f && mFinalTime < 12.5f)
        {
            auto* tear = PlacedActor("TearDrop").Resolve();
            const float t = (mFinalTime - 11.f) / 1.5f;
            tear->GetComponent<toy::MeshComponent>()->SetVisible(true);
            tear->SetPosition(Vector3(.17f, 2.34f - .65f * t * t, 3.59f + .13f * t));
        }
        if (crossed(12.5f))
        {
            PlacedActor("TearDrop").Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(false);
        }
        if (crossed(15.f))
        {
            shot(Vector3(0, 2.21f, 4.9f), position + Vector3(0, .11f, 0), 1.35f);
        }
    }
    const bool memory = phase == "VillageReturnFinalMemory";
    if (hug == 1.f && !embracing && (!memory || mFinalTime >= 15.f))
    {
        auto* petal = PlacedActor("SupperPetal").Resolve();
        const float fall = memory ? 1.f - Ease((mFinalTime - 15.f) / 3.4f) : 0.f;
        petal->GetComponent<toy::MeshComponent>()->SetVisible(true);
        petal->SetScale(.32f);
        petal->SetPosition(position + Vector3(.223f, .173f, .215f) +
                           Vector3(.36f * std::sin(fall * 8.f), 1.25f * fall, .1f * fall));
        petal->SetRotation(Quaternion::Concatenate(Quaternion(Vector3::UnitX, 1.2f + 5.f * fall),
                                                  Quaternion(Vector3::UnitZ, .65f + 6.f * fall)));
    }
    if (memory && crossed(20.f))
    {
        EmitSignal("OniTaiji.TeacherReturns");
    }
    if (phase == "VillageReturnFinalTeacher")
    {
        auto* master = PlacedPrefab("ReturningMaster").Resolve();
        if (!master)
        {
            RequestChange("Title");
            return;
        }
        const float walk = std::min(1.f, mFinalTime / 3.6f);
        master->SetPosition(Vector3::Lerp(Vector3(-6, 0, 1), Vector3(-1.85f, 0, 3), walk));
        toy::kit::FaceTowardPointXZ(*master, position);
        if (entered)
        {
            master->PlayAnimation(mTeacherWalk);
            shot(Vector3(5, 3.4f, 1.f), Vector3(-1, 1.5f, 3.5f), 0.f);
        }
        if (crossed(3.6f))
        {
            master->CrossFadeAnimation(mTeacherIdle, .25f);
            shot(Vector3(.32f, 2.3f, 4.25f), Vector3(-1.85f, 2.2f, 3), 0.f);
        }
        if (crossed(9.2f))
        {
            shot(Vector3(0, 2.45f, 5.1f), Vector3(0, 2.1f, 3.3f), 0.f);
        }
        if (crossed(13.3f))
        {
            shot(Vector3(0, 2.55f, 5.65f), Vector3(-.85f, 1.98f, 3), 0.f);
        }
    }
    if (phase == "VillageReturnFinalTeacher" && crossed(21.f))
    {
        EmitSignal("OniTaiji.ChooseName");
    }
    if (phase == "VillageReturnFinalName")
    {
        if (entered)
        {
            auto* master = PlacedPrefab("ReturningMaster").Resolve();
            if (!master)
            {
                RequestChange("Title");
                return;
            }
            master->SetPosition(Vector3(-1.85f, 0, 3));
            toy::kit::FaceTowardPointXZ(*master, position);
            shot(Vector3(4.7f, 3.9f, 1.3f), Vector3(-.45f, 1.6f, 4), 0.f);
        }
        if (crossed(13.4f))
        {
            shot(Vector3(0, 2.47f, 5.38f), Vector3(0, 2.07f, 3.36f), 0.f);
        }
        SetCurtain(Ease((mFinalTime - 17.4f) / 2.15f), Vector3::One);
    }
    if (phase == "VillageReturnFinalName" && crossed(20.f))
    {
        EmitSignal("OniTaiji.RollCredits");
    }
    if (phase == "VillageReturnFinalCredits")
    {
        UpdateCredits();
    }
}
} // namespace onitaiji
