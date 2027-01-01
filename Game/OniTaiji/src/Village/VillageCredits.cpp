#include "VillageScene.h"
#include "ToyLib.h"
#include "Asset/AssetManager.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "KitGameplay/MovementUtil.h"
#include "Physics/GravityComponent.h"
#include <algorithm>
#include <cmath>

namespace onitaiji
{
namespace
{
struct Credit
{
    const char* role{};
    const char* name{};
};

constexpr std::array kRoll{
    Credit{"鬼退治", "ＯＮＩＴＡＩＪＩ"},
    Credit{"旅の仲間", "犬丸　　翡翠　　猿吉"},
    Credit{"村の家族", "お爺さん　　お婆さん"},
    Credit{"四人の誓い", "師匠　　羅刹丸"},
    Credit{"音楽", "MusMus"},
    Credit{"ゲームエンジン", "ToyLib　　ToyKit"},
    Credit{"制作", "ToyLibStudio"}
};
// 村と同じシーンで背景だけを入れ替え、曲とロールを途切れさせない。
const Vector3 kStage(0, 160, 0);
}

toy::Actor* VillageScene::AddScenery(const std::string& path, Vector3 position, float scale)
{
    auto* assets = GetApp()->GetAssetManager();
    const auto [mount, relative] = assets->SplitPath("Definitions/" + path + ".glb");
    auto mesh = assets->GetMesh(mount, relative);
    if (!mesh)
    {
        RequestChange("Title");
        return nullptr;
    }
    auto* prop = CreateActor<toy::Actor>();
    prop->SetPosition(position);
    prop->SetScale(scale);
    prop->CreateComponent<toy::MeshComponent>()->SetMesh(mesh);
    // 回想の地形は通常のステージと同じく、配置物の画風から除外する。
    if (path.starts_with("Objects/"))
    {
        UseSceneRendering(*prop);
    }
    return prop;
}

void VillageScene::ClearCreditSet()
{
    for (const auto& handle : mCredits.mSet)
    {
        if (auto* prop = handle.Resolve())
        {
            prop->DestroyActor();
        }
    }
    mCredits.mSet.clear();
    mCredits.mMoving = {};
}

void VillageScene::BeginCredits()
{
    const auto& shots = mDirection.cuts.at("FinalCredits").shots;
    if (shots.size() != kRoll.size())
    {
        throw std::runtime_error("FinalCredits requires one shot per credit");
    }
    for (int index = 0; index < static_cast<int>(kRoll.size()); ++index)
    {
        mReturnCut.Tween(shots[index].duration, [this, index](float t)
        {
            SampleCredits(index, t);
        });
    }
}

void VillageScene::SampleCredits(int index, float t)
{
    const float wave = std::sin(t * Math::Pi * 4.f);
    auto* dog = dynamic_cast<toy::kit::Character*>(PlacedPrefab(kDog).Resolve());
    auto* bird = dynamic_cast<toy::kit::Character*>(PlacedPrefab("FlyingHisui").Resolve());
    auto* monkey = dynamic_cast<toy::kit::Character*>(PlacedPrefab("RunningSarukichi").Resolve());
    auto* master = PlacedPrefab("ReturningMaster").Resolve();
    if (!dog || !bird || !monkey || !master)
    {
        RequestChange("Title");
        return;
    }
    if (!mCredits.mRole)
    {
        const auto label = [&](int size, Vector3 color)
        {
            auto* text = CreateActor<toy::Actor>()->CreateComponent<toy::TextSpriteComponent>(175);
            text->SetIsTopLeft(false);
            text->SetFont(StandardFont(size));
            text->SetShadow(Vector2(2, 2), .95f);
            text->SetColor(color);
            return text;
        };
        mCredits.mRole = label(22, Vector3(1, .88f, .55f));
        mCredits.mName = label(32, Vector3::One);
        master->SetPosition(Vector3(-1.85f, 0, 3));
        toy::kit::FaceTowardPointXZ(*master, mPlayer->GetPosition());
        for (auto* friendBody : {dog, bird, monkey})
        {
            friendBody->SetCollisionEnabled(false);
            if (auto* gravity = friendBody->Gravity())
            {
                gravity->SetTickEnabled(false);
            }
        }
    }
    if (mCredits.mShot != index)
    {
        ClearCreditSet();
        mCredits.mShot = index;
        mCredits.mRole->SetText(kRoll[index].role);
        mCredits.mName->SetText(kRoll[index].name);
        dog->SetVisible(index == 0);
        bird->SetVisible(index == 1);
        monkey->SetVisible(index == 2);
        const auto place = [&](std::string path, Vector3 pos = {}, float scale = 1.f, bool moving = false)
        {
            if (auto* prop = AddScenery(path, kStage + pos, scale))
            {
                mCredits.mSet.push_back(prop->GetHandle());
                if (moving)
                {
                    mCredits.mMoving = prop->GetHandle();
                }
            }
        };
        switch (index)
        {
        case 0:
            place("Objects/SummerHill");
            place("Objects/MeadowRidge", {}, .38f);
            place("Objects/PeachTree", Vector3(5, 0, -4));
            for (int i = -3; i <= 3; ++i)
            {
                place("Objects/SilverGrass", Vector3(3.f * i, 0, -3.f - std::abs(i)), .8f);
            }
            place("Objects/MeadowButterfly", {}, 1.4f, true);
            dog->PlayAnimation(mRun.mRunClip);
            break;
        case 1:
            place("Objects/WinterRidge", {}, .45f);
            place("Terrain/Snow");
            place("Objects/FrostCedar", Vector3(7, 0, -5));
            place("Objects/FrostCedar", Vector3(-5, 0, -9), .85f);
            bird->PlayAnimation(mSecondWave.mGlideClip);
            break;
        case 2:
            place("Objects/MountainRock");
            place("Objects/SummitRidge", {}, .45f);
            place("Objects/AutumnMaple", Vector3(4, 0, -3));
            place("Objects/PassJizo", Vector3(-3, 0, -2));
            place("Objects/Peach", {}, .72f, true);
            monkey->PlayAnimation(mThirdWave.mMonkeyIdle);
            break;
        case 3:
            place("Terrain/Coast");
            place("Objects/CoastView");
            place("Objects/CoastSurf");
            place("Objects/CoastBoat", {}, 1.f, true);
            break;
        case 4:
            place("Objects/IslandRock");
            place("Objects/OniReef", {}, .6f);
            place("Objects/OniAltar", Vector3(0, 0, -4));
            place("Objects/PeachTree", Vector3(3.6f, 0, -5));
            place("Objects/IslandBloom", Vector3(0, .4f, 0), 1.f, true);
            break;
        case 5:
            place("Terrain/River");
            place("Objects/RiverView");
            place("Objects/RiverCurrent");
            place("Objects/PeachTree", Vector3(4, 0, -2));
            place("Objects/SupperPetal", {}, 1.f, true);
            break;
        }
    }
    auto* prop = mCredits.mMoving.Resolve();
    if (!prop && index != 1 && index != 6)
    {
        RequestChange("Title");
        return;
    }
    const auto& shot = mDirection.cuts.at("FinalCredits").shots[index];
    Vector3 eye(shot.eye[0], shot.eye[1], shot.eye[2]);
    Vector3 target(shot.target[0], shot.target[1], shot.target[2]);
    switch (index)
    {
    case 0:
    {
        const Vector3 run(-5 + 10 * t, 0, .55f * wave);
        dog->SetPosition(kStage + run);
        prop->SetPosition(kStage + run + Vector3(1.65f, 1.8f + .35f * wave, .3f));
        toy::kit::FaceTowardPointXZ(*dog, prop->GetPosition());
        prop->SetRotation(Quaternion(Vector3::UnitZ, std::sin(t * 80.f)));
        eye += Vector3(10 * t, 0, .55f * wave);
        target += Vector3(10 * t, 0, .55f * wave);
        break;
    }
    case 1:
        target += Vector3(t * 12.f, wave * .4f, 0);
        bird->SetPosition(kStage + target);
        toy::kit::FaceTowardPointXZ(*bird, kStage + target + Vector3(1, 0, .35f));
        eye += Vector3(t * 12.f, wave * .4f, 0);
        break;
    case 2:
        monkey->SetPosition(kStage);
        toy::kit::FaceTowardPointXZ(*monkey, kStage + Vector3(0, 0, 1));
        prop->SetPosition(kStage + Vector3(0, .34f + .04f * wave, .52f));
        eye.x -= 4 * t;
        break;
    case 3:
        prop->SetPosition(kStage + target + Vector3(0, -.95f + .06f * wave, 0));
        prop->SetRotation(Quaternion(Vector3::UnitZ, .025f * wave));
        eye.z -= 5 * t;
        break;
    case 4:
        prop->SetScale(.05f + .95f * std::min(1.f, t * 3.f));
        target.y -= t;
        eye += Vector3(-t, -t, -4 * t);
        break;
    case 5:
        target += Vector3(12 * t, .025f * wave, 0);
        prop->SetPosition(kStage + target);
        prop->SetRotation(Quaternion(Vector3::UnitY, t * 5.f));
        eye += Vector3(12 * t, .025f * wave, 0);
        break;
    default:
        eye += Vector3(t, t, 0);
        break;
    }
    const auto offset = index == 6 ? Vector3::Zero : kStage;
    auto* camera = GetApp()->GetCameraManager();
    camera->FollowTemporaryView(mDeparture.mView, eye + offset, target + offset);
    const auto ui = GetApp()->GetRenderer()->GetUIScaleInfo();
    const float x = ui.virtualW * .25f;
    const float y = ui.virtualH * (.83f - .58f * t);
    mCredits.mRole->GetOwner()->SetPosition(Vector3(x, y - 32.f, 0));
    mCredits.mName->GetOwner()->SetPosition(Vector3(x, y + 6.f, 0));
    SetCurtain(std::clamp(1.f - std::min(t, 1.f - t) * 8.f, 0.f, 1.f), index == 0 && t < .5f ? Vector3::One : Vector3::Zero);
}
} // namespace onitaiji
