#include "KitScenario/Cutscene/ShotSequence.h"
#include "OnigashimaScene.h"
#include "PeachCommands.h"
#include "Camera/CameraManager.h"
#include "Graphics/Mesh/MeshComponent.h"
#include "KitGameplay/MovementUtil.h"
#include <algorithm>

namespace onitaiji
{
namespace
{
constexpr std::array kPeaches{"GateLife", "GateMemory", "GatePurify"};
constexpr std::array kEffects{"PeachLife", "PeachMemory", "PeachPurify"};
const std::array kOffsets{Vector3(-2.2f, -1.2f, .4f), Vector3(0, 2.1f, .4f), Vector3(2.2f, -1.2f, .4f)};
const std::array kColors{Vector3(.26f, 1.f, .38f), Vector3(.42f, .78f, 1.f), Vector3(1.f, .23f, .08f)};

size_t ChargedPeaches(std::string_view phase)
{
    if (phase == "IslandGateMemory" || phase == "IslandAltarCoreMemory")
    {
        return 1;
    }
    if (phase == "IslandGatePurify" || phase == "IslandAltarCorePurify")
    {
        return 2;
    }
    return phase == "IslandGateOpening" || phase == "IslandAltarCoreCleansing" ? 3 : 0;
}
}

bool OnigashimaScene::PrepareIslandGate()
{
    auto* door = PlacedActor("OniGate").Resolve();
    auto* mark = PlacedActor("GateMark").Resolve();
    if (!door || !mark || !mark->GetComponent<toy::MeshComponent>())
    {
        return false;
    }
    mDoorOrigin = door->GetPosition();
    const auto& phase = Phases().Current();
    const bool open = phase == "IslandGateOpen" || phase.starts_with("IslandAltar");
    // 地面用の三つ渦を立てて、扉の金の紋の手前に重ねる。
    mark->SetPosition(mDoorOrigin + Vector3(0, 3.45f, .95f));
    mark->SetRotation(Quaternion(Vector3::UnitX, Math::Pi * .5f));
    mark->GetComponent<toy::MeshComponent>()->SetVisible(phase.starts_with("IslandGate") && !open);
    for (size_t i = 0; i < kPeaches.size(); ++i)
    {
        auto* peach = PlacedActor(kPeaches[i]).Resolve();
        auto* mesh = peach ? peach->GetComponent<toy::MeshComponent>() : nullptr;
        if (!mesh)
        {
            return false;
        }
        peach->SetPosition(mark->GetPosition() + kOffsets[i]);
        peach->SetScale(.72f);
        mesh->SetContourColor(kColors[i]);
        mesh->SetContourFactor(1.09f);
        mesh->SetVisible(i < ChargedPeaches(phase));
    }
    return !open || SetPlacementActive("OniGate", false);
}

bool OnigashimaScene::NearIslandGate() const
{
    return mPlayer && mPlayer->GetPosition().z > mDoorOrigin.z &&
        toy::kit::NearXZ(mPlayer->GetPosition(), mDoorOrigin, Phases().Current() == "IslandClear" ? 8.f : 11.f);
}

std::string OnigashimaScene::GateObjective() const
{
    const auto& phase = Phases().Current();
    if (phase == "IslandClear")
    {
        return "影の軍勢を撃退した！　犬丸「また匂いがする。あの鬼門の向こうだ！」";
    }
    if (phase == "IslandGateOpen")
    {
        return "鬼門が開いた！　犬丸「お爺さん、もうすぐだよ！」";
    }
    if (phase == "IslandGateOpening")
    {
        return "三つの桃が共鳴し、鬼門の封印が解けた！";
    }
    if (!NearIslandGate())
    {
        return "鬼門の黒い印に近づこう";
    }
    if (phase == "IslandGateLife")
    {
        return "鬼門に黒い印が浮かんだ！　" + CommandLabel(toy::Button::DPadLeft) + "　草原の桃で生命を吹き込もう";
    }
    if (phase == "IslandGateMemory")
    {
        return CommandLabel(toy::Button::DPadUp) + "　雪原の桃で封印の記憶を呼び起こそう";
    }
    return CommandLabel(toy::Button::DPadRight) + "　山岳の桃の破邪の力で黒い印を砕こう";
}

void OnigashimaScene::UsePeach(const toy::InputState& input)
{
    const auto& phase = Phases().Current();
    const bool core = phase.starts_with("IslandAltarCore");
    if (!core && !phase.starts_with("IslandGate"))
    {
        FieldScene::UsePeach(input);
        return;
    }
    // 儀式では生命を門や核に注ぐ。仲間が全快していても発動する。
    const auto index = ChargedPeaches(phase);
    if (index >= kPeachCommands.size() || !(core ? NearCore() : NearIslandGate()) ||
        !PeachPressed(input, kPeachCommands[index].button))
    {
        return;
    }
    auto* peach = PlacedActor(kPeaches[index]).Resolve();
    peach->GetComponent<toy::MeshComponent>()->SetVisible(true);
    PlayParticle(kEffects[index], peach->GetPosition());
    kPeachCommands[index].cue.Play(GetApp());
    EmitSignal(core ? "OniTaiji.CorePeach" : "OniTaiji.GatePeach");
}

// 鬼門で使った三つの桃を核の周囲に展開し、最後に中心へ集める。
void OnigashimaScene::UpdateCorePeaches(const Vector3& center, float merge)
{
    const auto count = ChargedPeaches(Phases().Current());
    const auto spin = Quaternion(Vector3::UnitZ, 2.f * Math::Pi * merge * merge);
    for (size_t i = 0; i < kPeaches.size(); ++i)
    {
        auto* peach = PlacedActor(kPeaches[i]).Resolve();
        peach->SetPosition(center + Vector3::Transform(kOffsets[i], spin) * (1.f - merge));
        peach->GetComponent<toy::MeshComponent>()->SetVisible(i < count && merge < 1.f);
    }
}

void OnigashimaScene::UpdateIslandGate(float dt)
{
    const auto& phase = Phases().Current();
    if (phase == "IslandClear" && NearIslandGate())
    {
        mCooldowns = {};
        auto* mark = PlacedActor("GateMark").Resolve();
        mark->GetComponent<toy::MeshComponent>()->SetVisible(true);
        PlayParticle("ShadowBurst", mark->GetPosition());
        sound::kBlackMark.Play(GetApp());
        EmitSignal("OniTaiji.GateMarked");
        return;
    }
    if (phase != "IslandGateOpening")
    {
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    auto* mark = PlacedActor("GateMark").Resolve();
    const auto center = mark->GetPosition();
    if (mIslandCut.BeginPhase(Phases().Current()))
    {
        const auto& cut = mDirection.cuts.at("GateOpening");
        const float release = cut.cues.at("Break");
        sound::kResonance.Play(GetApp());
        toy::kit::cutscene::StageShot(mIslandCut, cut.shots.at(0), center);
        mIslandCut.Tween(release, [this, center](float t)
        {
            const auto spin = Quaternion(Vector3::UnitZ, Math::Pi * t * t);
            for (size_t i = 0; i < kPeaches.size(); ++i)
            {
                auto* peach = PlacedActor(kPeaches[i]).Resolve();
                peach->SetPosition(center + Vector3::Transform(kOffsets[i], spin) * (1.f - t * t));
            }
        }).Do([this, mark, center]()
        {
            for (const auto* id : kPeaches)
            {
                PlacedActor(id).Resolve()->GetComponent<toy::MeshComponent>()->SetVisible(false);
            }
            mark->GetComponent<toy::MeshComponent>()->SetVisible(false);
            PlayParticle("PeachPurify", center, 1.6f);
            sound::kSealBreak.Play(GetApp());
            sound::kIslandRumble.Play(GetApp());
        }).Tween(cut.Duration() - release, [this](float t)
        {
            PlacedActor("OniGate").Resolve()->SetPosition(mDoorOrigin - Vector3::UnitY * (10.f * t * t * (3.f - 2.f * t)));
        });
    }
    if (mIslandCut.Update(dt, *camera, mIslandView))
    {
        toy::kit::cutscene::CancelView(*camera, mIslandView);
        if (!SetPlacementActive("OniGate", false))
        {
            RequestChange("Title");
            return;
        }
        EmitSignal("OniTaiji.GateOpened");
    }
}

} // namespace onitaiji
