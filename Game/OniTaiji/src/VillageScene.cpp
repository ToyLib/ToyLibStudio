#include "VillageScene.h"
#include "Utils/Log.h"
#include "Engine/Core/Application.h"
#include "KitGameplay/MovementUtil.h"
#include "Graphics/Light/PointLightComponent.h"
#include "Graphics/Effect/ParticleComponent.h"
#include "KitCharacter/Combat/Health.h"
#include "Graphics/Mesh/PrimitiveComponent.h"
#include <cmath>
#include <utility>
#include <array>
#include <algorithm>

namespace onitaiji
{

namespace
{
constexpr float kPurifyRadius{4.f};
constexpr float kRevealDuration{12.f};
constexpr std::array kPowerKeys{toy::Button::DPadLeft, toy::Button::DPadUp, toy::Button::DPadRight};
constexpr std::array kPowerNames{"← 生命", "↑ 記憶", "→ 破邪"};
constexpr std::array kCooldownSeconds{15.f, 6.f, 4.f};
constexpr float kSealBreak{3.5f};
constexpr float kRiseEnd{kSealBreak + 3.f};
constexpr float kReturnView{kRiseEnd + 2.f};
}

void VillageScene::BindObjectiveText()
{
    // 祖父母の両方に話を聞く各段階の目標を確認する。
    const auto& phases = Phases().Desc().phases;
    for (const auto* phase : {"Home", "OldPromise", "AskElders"})
    {
        const auto state = phases.find(phase);
        for (const auto* id : {"Grandfather", "Grandmother"})
        {
            if (state == phases.end() || std::ranges::none_of(state->second.transitions,
                [id](const auto& transition) { return transition.objective == id; }))
            {
                toy::LogError("Village: missing objective %s/%s", phase, id);
                RequestChange("Title");
                return;
            }
        }
    }

    Hud().BindText("PeachKeys", [this]() -> std::string
    {
        const auto& phase = Phases().Current();
        if ((phase != "PeachPowers" && phase != "SealPurified") || mLost)
        {
            return {};
        }
        std::string keys;
        for (std::size_t i = 0; i < kPowerNames.size(); ++i)
        {
            keys += kPowerNames[i];
            if (mCooldowns[i] > 0.f)
            {
                keys += " " + std::to_string(static_cast<int>(std::ceil(mCooldowns[i]))) + "秒";
            }
            keys += "　　";
        }
        return keys;
    });
    Hud().BindText("Objective", [this]() -> std::string
    {
        const auto& phase = Phases().Current();
        const auto& goals = Phases().Objectives();
        if (phase == "Dusk")
        {
            return "……ひぐらしの声が、やんだ。";
        }
        if (phase == "BeyondShrine")
        {
            return "犬丸を追って、祠の奥から清流へ向かおう";
        }
        if (phase == "HomeAgain")
        {
            return "故郷の村　帰郷の章を終えた　自由に散策しよう";
        }
        if (phase == "OldFriends")
        {
            if (mNightTime >= 9.f)
            {
                return "……祠の紋が、桃の光に応えている。";
            }
            if (mNightTime >= 4.f)
            {
                return "桃太郎「袋の中が、あったかい……！」";
            }
            return "桃太郎「親友だったのに……どうして師匠はぼくに鬼退治を？」";
        }
        if (phase == "Unseal")
        {
            return mUnsealTime < kSealBreak ? "三つの桃の光が、ひとつの紋に重なる……。"
                                            : "封印が解け、石段の奥から古い石碑がせり上がる。";
        }
        if (phase == "AfterOath")
        {
            return "桃太郎「刀を取らずにすむ道……じゃあ、どうしてぼくに剣を？」";
        }
        if (phase == "PeachPowers" || phase == "SealPurified")
        {
            if (mHintTime > 0.f)
            {
                return mPeachHint;
            }
            if (phase == "SealPurified")
            {
                return mBeast.Resolve() && !mBeast.Resolve()->IsDefeated()
                    ? "霧が晴れた！　残った影の獣を倒そう" : "犬丸「もう、あの影の匂いはしないよ！」";
            }
            if (mRevealTime > 0.f)
            {
                return "祠の前の印に近づき、右で浄化しよう　残り" +
                    std::to_string(static_cast<int>(std::ceil(mRevealTime))) + "秒";
            }
            return "三つの桃の力　上で祠の前に隠れた印を探そう";
        }
        if (phase == "ShadowBattle" || phase == "PeachLesson")
        {
            if (mBeastCount > 0 && (!mBeast.Resolve() || mBeast.Resolve()->IsDefeated()))
            {
                return "……倒したはずの影が、また霧の中に集まっていく。";
            }
            return mBeastCount > 1 ? "犬丸「また出てきた！　桃太郎、あの霧からだ！」"
                                   : "犬丸と影の獣を倒そう　L2＋B 剣攻撃　L2＋Y 火球";
        }
        if (phase == "PromiseKept")
        {
            if (mMistTime >= 3.f)
            {
                return "祠から黒い霧があふれ、石灯籠の火が消えていく……。";
            }
            return "桃太郎「羅刹丸は……ずっとぼくを守ってくれてたんだ」";
        }
        if (phase == "Stele")
        {
            return "桃太郎「この角……羅刹丸だ。隣の三人は……？」";
        }
        if (phase == "NightShrine")
        {
            const auto* shrine = PlacedActor("PeachShrine").Resolve();
            if (shrine && mPlayer && toy::kit::NearXZ(mPlayer->GetPosition(), shrine->GetPosition(), 4.5f))
            {
                return "三つの桃が、祠の前で静かに脈打っている。";
            }
            return "三つの桃を持って、光の柱が立つ祠へ向かおう";
        }
        if (phase == "Home" || phase == "OldPromise" || phase == "AskElders")
        {
            if (auto it = goals.find("Grandfather"); it != goals.end() && it->second.Complete())
            {
                return "井戸のそばのお婆さんに話しかけよう";
            }
            if (auto it = goals.find("Grandmother"); it != goals.end() && it->second.Complete())
            {
                return "茅葺きの家の前のお爺さんに話しかけよう";
            }
            if (phase == "AskElders")
            {
                return "師匠と羅刹丸のことを、お爺さんとお婆さんに聞こう";
            }
            return phase == "Home" ? "故郷の村　お爺さんとお婆さんにただいまを言おう"
                                   : "師匠と同じ桃の紋だ……　二人に話を聞いてみよう";
        }
        if (phase == "FindShrine")
        {
            return "石灯籠をたどり、村の奥の祠を調べよう";
        }
        return {};
    });
}

namespace
{
constexpr float kExploreSeconds{12.f};
constexpr std::array kPeaches{"FieldGlow", "SnowGlow", "MountainGlow"};
const std::array kColors{Vector3(.26f, 1.f, .38f), Vector3(.42f, .78f, 1.f), Vector3(1.f, .23f, .08f)};
constexpr auto kDog{"InumaruCompanion"};
constexpr std::array kRoute{"LanternBend", "ShrineSide", "ShrineBack", "RiverPath"};
}

void VillageScene::DefineWorld()
{
    if (mProgress->SawRiverMemory())
    {
        SetInitialPhase("AskElders");
    }
    for (const auto* role : {"YoungMaster", "Rasetsumaru", "YoungGrandfather", "YoungGrandmother"})
    {
        RegisterCast(role);
    }
    RegisterCast(kDog, [this](const toy::kit::MotionDesc& motions)
    {
        mBarkClip = motions.custom.at("bark");
        mRunClip = motions.chase;
    }, "VillageDog");
    OnEnemySpawned("ShadowBeast", [this](toy::kit::Character& beast)
    {
        if (++mBeastCount == 1 && mPlayer)
        {
            toy::kit::FaceTowardPointXZ(*mPlayer, beast.GetPosition());
        }
        mBeast = beast.GetTargetHandle();
        PlayParticle("ShadowBurst", beast.GetPosition());
    });
    SetPhaseScenarioPlayer([this](const std::string& scenario)
    {
        if (scenario == "VillageOath")
        {
            PlayOath(scenario);
            return;
        }
        if (scenario == "VillageThreePeaches" || scenario == "PeachLesson")
        {
            const auto granny = PlacedPrefab("Grandmother");
            if (!granny.Resolve() || !Dialogue() || !Dialogue()->PlaySolo(scenario, {"Grandmother", granny}))
            {
                toy::LogError("Village: cannot play %s", scenario.c_str());
                RequestChange("Title");
            }
            return;
        }
        const auto handle = PlacedPrefab(kDog);
        auto* dog = dynamic_cast<toy::kit::Character*>(handle.Resolve());
        if (scenario == "InumaruPromise")
        {
            if (!dog || !mPlayer || !Dialogue() ||
                !Dialogue()->Play(scenario, {"Momotaro", mPlayer->GetTargetHandle()}, {kDog, handle}))
            {
                toy::LogError("Village: cannot play %s", scenario.c_str());
                RequestChange("Title");
                return;
            }
            dog->SetDialogueMotionEnabled(true);
            return;
        }
        if (!dog || !Dialogue() || !Dialogue()->PlaySolo(scenario, {kDog, handle}))
        {
            toy::LogError("Village: cannot play %s", scenario.c_str());
            RequestChange("Title");
            return;
        }
        dog->SetDialogueMotionEnabled(true);
        dog->PlayAnimationOnce(mBarkClip);
    });
}

void VillageScene::OnLayoutLoaded()
{
    // 同じ犬丸の定義から、演者が退場した後にだけ戦闘用の仲間を生成する。
    const auto it = Companions().find(kDog);
    if (it == Companions().end())
    {
        toy::LogError("Village: missing Inumaru companion");
        RequestChange("Title");
        return;
    }
    RegisterCompanion(kDog, [this, spawn = it->second](const toy::kit::PlacementDesc& item)
    {
        mJoinBattle = [this, spawn, placement = item]() mutable
        {
            placement.position = mGuardPosition;
            spawn(placement);
        };
    });
}

void VillageScene::OnCharactersPlaced()
{
    // タイトルから第二幕を始める際に第一幕の所持品を復元する。
    if (bag && !mProgress->SawRiverMemory())
    {
        const int missing = static_cast<int>(kGuardians.size()) - bag->Count("Peach");
        if (missing > 0 && !bag->Add("Peach", missing))
        {
            toy::LogError("Village: cannot restore peaches");
            RequestChange("Title");
            return;
        }
        for (const auto& guardian : kGuardians)
        {
            mProgress->RecordPeach(guardian.id);
        }
    }
    for (const auto* id : kPeaches)
    {
        auto* peach = PlacedActor(id).Resolve();
        auto* mesh = peach ? peach->GetComponent<toy::MeshComponent>() : nullptr;
        if (!mesh)
        {
            toy::LogError("Village: missing peach %s", id);
            RequestChange("Title");
            return;
        }
        mesh->SetVisible(false);
    }
    auto* seal = PlacedActor("ShadowSeal").Resolve();
    if (!seal || !seal->GetComponent<toy::MeshComponent>())
    {
        toy::LogError("Village: missing ShadowSeal");
        RequestChange("Title");
        return;
    }
    auto* light = seal->CreateComponent<toy::PointLightComponent>();
    light->SetLocalOffset(Vector3(0, 1.3f, 0));
    light->SetColor(Vector3(.24f, .67f, 1.f));
    light->SetIntensity(3.f);
    light->SetRadius(5.f);
    RevealSeal(false);
    auto* stele = PlacedActor("OathStele").Resolve();
    auto* stone = stele ? stele->GetComponent<toy::MeshComponent>() : nullptr;
    if (!stone)
    {
        toy::LogError("Village: missing OathStele");
        RequestChange("Title");
        return;
    }
    mStelePosition = stele->GetPosition();
    const bool retry = Phases().Current() == "PromiseKept";
    stone->SetVisible(retry);
    if (mProgress->SawRiverMemory())
    {
        SetLanterns(0);
    }
    if (retry && mPlayer)
    {
        const auto* approach = FindMarker("ShrineApproach");
        const auto* spot = FindMarker("PromiseRight");
        auto* dog = PlacedPrefab(kDog).Resolve();
        if (!approach || !spot || !dog)
        {
            toy::LogError("Village: missing retry placement");
            RequestChange("Title");
            return;
        }
        mPlayer->SetPosition(approach->position);
        dog->SetPosition(spot->position);
        toy::kit::FaceTowardPointXZ(*dog, mPlayer->GetPosition());
    }
    if (mPlayer && Phases().Current() == "AskElders")
    {
        if (const auto* approach = FindMarker("ShrineApproach"))
        {
            mPlayer->SetPosition(approach->position);
            if (auto* dog = PlacedPrefab(kDog).Resolve())
            {
                dog->SetPosition(approach->position + Vector3(3, 0, 0));
            }
            toy::kit::FaceTowardPointXZ(*mPlayer, Vector3(0, 0, 3));
        }
    }
}

void VillageScene::ProcessInput(const toy::InputState& input)
{
    const auto& phase = Phases().Current();
    if (phase == "Dusk" || phase == "InumaruRun" || phase == "OldFriends" || phase == "PeachSecret" ||
        phase == "Unseal" || phase == "TouchStele" || phase == "FourOaths" || phase == "OathBreak" ||
        phase == "AfterOath" || phase == "PromiseKept" || phase == "ShadowWarning")
    {
        ProcessPlayerInput({}, false);
        return;
    }
    if ((phase == "PeachPowers" || phase == "SealPurified") && mPlayer && !mPlayer->IsDefeated())
    {
        UsePeach(input);
    }
    FieldScene::ProcessInput(input);
}

void VillageScene::Update(float dt)
{
    FieldScene::Update(dt);
    if (!mPlayer || mLost || (Dialogue() && Dialogue()->IsPlaying()))
    {
        return;
    }
    if (Phases().Current() == "PromiseKept")
    {
        UpdateMist(dt);
    }
    else if (Phases().Current() == "ShadowBattle" && mJoinBattle)
    {
        mRetryPhase = "PromiseKept";
        auto join = std::exchange(mJoinBattle, {});
        join();
        if (PartyMembers().size() < 2)
        {
            toy::LogError("Village: failed to spawn Inumaru");
            RequestChange("Title");
            return;
        }
    }
    else if (Phases().Current() == "ShadowBattle")
    {
        if (mProgress->PeachPowersUnlocked())
        {
            EmitSignal("OniTaiji.PowersKnown");
        }
        else if (mBeastCount >= 2 && mBeast.Resolve() && mBeast.Resolve()->IsActive())
        {
            EmitSignal("OniTaiji.ShadowReturned");
        }
    }
    else if (Phases().Current() == "PeachPowers" || Phases().Current() == "SealPurified")
    {
        UpdatePeachPowers(dt);
    }
    else if (Phases().Current() == "Dusk" && mDarkRows < 0)
    {
        SetLanterns(0);
    }
    else if (Phases().Current() == "AfterOath" && mNightView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mNightView);
        mNightView = 0;
        ShowOath(false);
        // 石碑を左右どちらから調べても、犬丸が桃太郎と重ならない側に立つ。
        const auto* spot = FindMarker(mPlayer->GetPosition().x > 0.f ? "PromiseLeft" : "PromiseRight");
        auto* dog = PlacedPrefab(kDog).Resolve();
        if (!spot || !dog)
        {
            toy::LogError("Village: missing Inumaru or promise marker");
            RequestChange("Title");
            return;
        }
        dog->SetPosition(spot->position);
        toy::kit::FaceTowardPointXZ(*dog, mPlayer->GetPosition());
    }
    else if (Phases().Current() == "OldFriends")
    {
        UpdateNight(dt);
    }
    else if (Phases().Current() == "Unseal")
    {
        UpdateUnseal(dt);
    }
    else if (Phases().Current() == "HomeAgain")
    {
        mWalkTime += dt;
        if (mWalkTime >= kExploreSeconds)
        {
            EmitSignal("OniTaiji.Dusk");
        }
    }
    else if (Phases().Current() == "BeyondShrine")
    {
        // 祠の正面や横で遷移せず、左右どちらから回り込んでも道に入れる。
        const auto* path = FindMarker("RiverPath");
        if (path && toy::kit::NearXZ(mPlayer->GetPosition(), path->position, 3.f))
        {
            EmitSignal("OniTaiji.GoRiver");
        }
    }
    else if (Phases().Current() == "InumaruRun")
    {
        UpdateRun(dt);
    }
}

void VillageScene::RevealSeal(bool visible)
{
    auto* seal = PlacedActor("ShadowSeal").Resolve();
    seal->GetComponent<toy::MeshComponent>()->SetVisible(visible);
    seal->GetComponent<toy::PointLightComponent>()->SetEnabled(visible);
    mRevealTime = visible ? kRevealDuration : 0.f;
}

void VillageScene::UpdatePeachPowers(float dt)
{
    if (!mProgress->PeachPowersUnlocked())
    {
        mProgress->UnlockPeachPowers();
        PlayParticle("PeachLife", mPlayer->GetPosition());
    }
    for (auto& remaining : mCooldowns)
    {
        remaining = std::max(0.f, remaining - dt);
    }
    mHintTime = std::max(0.f, mHintTime - dt);
    if (mRevealTime > 0.f)
    {
        mRevealTime -= dt;
        if (mRevealTime <= 0.f)
        {
            RevealSeal(false);
        }
    }
}

void VillageScene::UsePeach(const toy::InputState& input)
{
    const auto key = std::ranges::find_if(kPowerKeys, [&](auto button) { return input.Pressed(button); });
    if (key == kPowerKeys.end() || !mProgress->PeachPowersUnlocked())
    {
        return;
    }
    const auto index = key - kPowerKeys.begin();
    mHintTime = 1.4f;
    if (mCooldowns[index] > 0.f)
    {
        mPeachHint = "桃に力が戻るまで、もう少し待とう";
        return;
    }
    auto* seal = PlacedActor("ShadowSeal").Resolve();
    if (*key == toy::Button::DPadLeft)
    {
        bool healed{};
        for (const auto& member : PartyMembers())
        {
            auto* body = dynamic_cast<toy::kit::Character*>(member.Resolve());
            const auto hp = body ? body->GetStatus() : std::nullopt;
            if (hp && !hp->defeated && hp->hp < hp->maxHp)
            {
                toy::kit::health::Heal(*body, 40);
                PlayParticle("PeachLife", body->GetPosition());
                healed = true;
            }
        }
        if (!healed)
        {
            mPeachHint = "みんな元気だ。回復の必要はない";
            return;
        }
        mPeachHint = "草原の桃がみんなの傷を癒した";
    }
    else if (Phases().Current() == "SealPurified")
    {
        mPeachHint = "この印はもう浄化されている";
        return;
    }
    else if (*key == toy::Button::DPadUp)
    {
        RevealSeal(true);
        PlayParticle("PeachMemory", seal->GetPosition());
        mPeachHint = "雪原の桃が、祠の前に黒い印を映し出した";
    }
    else
    {
        if (mRevealTime <= 0.f)
        {
            mPeachHint = "まず上で黒い印を見つけよう";
            return;
        }
        if (!toy::kit::NearXZ(mPlayer->GetPosition(), seal->GetPosition(), kPurifyRadius))
        {
            mPeachHint = "祠の前の印にもっと近づこう";
            return;
        }
        RevealSeal(false);
        PlayParticle("PeachPurify", seal->GetPosition());
        if (auto* mist = mMist.Resolve())
        {
            if (auto* effect = mist->GetComponent<toy::ParticleComponent>())
            {
                effect->Stop();
            }
        }
        SetLanterns(0);
        EmitSignal("OniTaiji.SealPurified");
        mPeachHint = "山岳の桃が印を浄化した。もう影の獣は復活しない！";
    }
    mCooldowns[index] = kCooldownSeconds[index];
}

void VillageScene::SetLanterns(int darkRows)
{
    if (darkRows == mDarkRows)
    {
        return;
    }
    mDarkRows = darkRows;
    // 左右三基ずつ。火袋を覆う薄い箱と点光源を同時に切り替える。
    for (int i = 0; i < 6; ++i)
    {
        auto* lantern = PlacedActor("StoneLantern" + std::to_string(i + 1)).Resolve();
        if (!lantern)
        {
            toy::LogError("Village: missing stone lantern %d", i + 1);
            RequestChange("Title");
            return;
        }
        auto* lamp = lantern->GetComponent<toy::PrimitiveComponent>();
        auto* light = lantern->GetComponent<toy::PointLightComponent>();
        if (!lamp)
        {
            lamp = lantern->CreateComponent<toy::PrimitiveComponent>();
            lamp->SetBox(Vector3(.72f, .57f, .72f));
            lamp->SetLocalPositon(Vector3(0, 2, 0));
            lamp->SetDrawMode(toy::PrimitiveDrawMode::Unlit);
        }
        if (!light)
        {
            light = lantern->CreateComponent<toy::PointLightComponent>();
            light->SetLocalOffset(Vector3(0, 2, 0));
            light->SetColor(Vector3(1.f, .48f, .12f));
            light->SetRadius(5.f);
            light->SetIntensity(2.2f);
        }
        const bool lit = i % 3 >= darkRows;
        lamp->SetColor(lit ? Vector3(1.f, .65f, .23f) : Vector3(.035f, .028f, .05f));
        light->SetEnabled(lit);
    }
}

void VillageScene::UpdateMist(float dt)
{
    const float previous = mMistTime;
    mMistTime += dt;
    if (mMistTime < 3.f)
    {
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    if (!mNightView)
    {
        const auto* eye = FindMarker("MistEye");
        const auto* source = FindMarker("MistSource");
        const auto* dog = PlacedPrefab(kDog).Resolve();
        auto* mist = source ? PlayParticle("ShadowMist", source->position) : nullptr;
        if (!eye || !dog || !mJoinBattle || !mist)
        {
            toy::LogError("Village: missing shadow battle setup");
            RequestChange("Title");
            return;
        }
        mMist = mist->GetHandle();
        mGuardPosition = dog->GetPosition();
        if (auto* shrine = PlacedActor("PeachShrine").Resolve())
        {
            if (auto* light = shrine->GetComponent<toy::PointLightComponent>())
            {
                light->SetEnabled(false);
            }
        }
        mNightView = camera->BeginTemporaryView(eye->position, source->position, .65f);
        if (!mNightView)
        {
            RequestChange("Title");
            return;
        }
    }
    // 祠から村の入口へ引きながら、霧に追いつかれた列から消灯する。
    // 戦闘中も残る薄い霧とは別に、消灯の間だけ道を走る濃い霧を放つ。
    constexpr float kWaveStart{4.5f};
    if (previous < kWaveStart && mMistTime >= kWaveStart)
    {
        const auto* source = FindMarker("MistSource");
        if (!source || !PlayParticle("ShadowWave", source->position))
        {
            toy::LogError("Village: missing ShadowWave");
            RequestChange("Title");
            return;
        }
    }
    const float travel = std::clamp((mMistTime - kWaveStart) / 4.f, 0.f, 1.f);
    if (travel > 0.f)
    {
        const float z = -5.f + 29.f * travel;
        camera->RetargetTemporaryView(mNightView, Vector3(0, 6.5f + 3.f * travel, z),
                                      Vector3(0, 1, z - 12.f), 0.f);
    }
    SetLanterns(mMistTime < kWaveStart ? 0 : travel < .4f ? 1 : travel < .96f ? 2 : 3);
    camera->UpdateTemporaryView(mNightView, dt);
    if (mMistTime >= 9.f)
    {
        camera->CancelTemporaryView(mNightView);
        mNightView = 0;
        EmitSignal("OniTaiji.LanternsOut");
    }
}

void VillageScene::UpdateNight(float dt)
{
    const float previous = mNightTime;
    mNightTime += dt;
    const float t = mNightTime - 4.f;
    if (t < 0.f)
    {
        return;
    }
    auto* camera = GetApp()->GetCameraManager();
    const auto center = mPlayer->GetPosition() + Vector3(0, 1.4f, 0);
    if (!mNightView)
    {
        toy::PostEffectDesc glow{};
        glow.stage0 = {.type = toy::PostEffectType::Bloom, .intensity = .55f};
        GetPostEffect().SetPostEffectOverride(glow);
        mNightView = camera->BeginTemporaryView(center + Vector3(0, 2.f, 7.f), center, .6f);
    }
    if (t < 5.f)
    {
        // 一つずつ袋から浮かび、桃太郎の周りを回ってから手元へ戻る。
        for (std::size_t i = 0; i < kPeaches.size(); ++i)
        {
            const float age = t - .55f * i;
            if (age <= 0.f)
            {
                continue;
            }
            auto* peach = PlacedActor(kPeaches[i]).Resolve();
            auto* mesh = peach->GetComponent<toy::MeshComponent>();
            auto* light = peach->GetComponent<toy::PointLightComponent>();
            if (!light)
            {
                light = peach->CreateComponent<toy::PointLightComponent>();
                light->SetColor(kColors[i]);
                light->SetLocalOffset(Vector3(0, .6f, .85f));
                light->SetRadius(4.f);
                mesh->SetContourFactor(1.06f);
                mesh->SetContourColor(kColors[i]);
                mesh->SetVisible(true);
            }
            const float rise = std::clamp(std::min(age, 5.f - t) / .8f, 0.f, 1.f);
            const float angle = t * 1.1f + i * 2.094395f;
            peach->SetScale(.85f * rise);
            peach->SetPosition(center + Vector3(1.7f * std::cos(angle), .5f + .35f * std::sin(age * 3.f),
                                               1.7f * std::sin(angle)) * rise);
            light->SetIntensity(rise * (3.f + std::sin(age * 5.f)));
        }
    }
    else if (previous < 9.f)
    {
        for (const auto* id : kPeaches)
        {
            auto* peach = PlacedActor(id).Resolve();
            peach->GetComponent<toy::MeshComponent>()->SetVisible(false);
            if (auto* light = peach->GetComponent<toy::PointLightComponent>())
            {
                light->SetEnabled(false);
            }
        }
        auto* shrine = PlacedActor("PeachShrine").Resolve();
        if (!shrine)
        {
            RequestChange("Title");
            return;
        }
        auto* beam = shrine->CreateComponent<toy::PrimitiveComponent>();
        beam->SetCylinder(.14f, 16.f);
        beam->SetLocalPositon(Vector3(0, 8, 0));
        beam->SetDrawMode(toy::PrimitiveDrawMode::Unlit);
        beam->SetColor(Vector3(1.f, .86f, .54f));
        beam->SetBlendAdd(true);
        auto* light = shrine->CreateComponent<toy::PointLightComponent>();
        light->SetLocalOffset(Vector3(0, 2, 2));
        light->SetColor(Vector3(1.f, .58f, .2f));
        light->SetIntensity(4.f);
        light->SetRadius(8.f);
        const auto pos = shrine->GetPosition();
        camera->RetargetTemporaryView(mNightView, pos + Vector3(0, 3, 12), pos + Vector3(0, 4, 0), 0.f);
    }
    camera->UpdateTemporaryView(mNightView, dt);
    if (t >= 7.4f)
    {
        camera->CancelTemporaryView(mNightView);
        mNightView = 0;
        GetPostEffect().SetPostEffectOverride(std::nullopt);
        EmitSignal("OniTaiji.ShrineLit");
    }
}

void VillageScene::UpdateUnseal(float dt)
{
    auto* camera = GetApp()->GetCameraManager();
    auto* shrine = PlacedActor("PeachShrine").Resolve();
    auto* stele = PlacedActor("OathStele").Resolve();
    auto* beam = shrine ? shrine->GetComponent<toy::PrimitiveComponent>() : nullptr;
    auto* light = shrine ? shrine->GetComponent<toy::PointLightComponent>() : nullptr;
    if (!stele || !beam || !light)
    {
        toy::LogError("Village: missing shrine effects");
        RequestChange("Title");
        return;
    }
    const auto crest = shrine->GetPosition() + Vector3(0, 2.38f, 1.65f);
    if (!mNightView)
    {
        // どの方向から調べても、紋と石碑が手前の桃太郎に隠れないようにする。
        mNightView = camera->BeginTemporaryView(crest + Vector3(0, .6f, 6.f), crest, 0.f);
        if (!mNightView)
        {
            RequestChange("Title");
            return;
        }
        mPlayer->SetVisible(false);
        toy::PostEffectDesc glow{};
        glow.stage0 = {.type = toy::PostEffectType::Bloom, .intensity = .65f};
        GetPostEffect().SetPostEffectOverride(glow);
    }
    const float previous = mUnsealTime;
    mUnsealTime += dt;
    const float t = mUnsealTime;
    if (previous < kSealBreak)
    {
        // 三色の桃が紋を囲み、光の柱と一緒に紋の中心へ吸い込まれる。
        const float gather = std::clamp((kSealBreak - t) / 1.1f, 0.f, 1.f);
        beam->SetAxisScale(Vector3(1, gather, 1));
        beam->SetLocalPositon(Vector3(0, 8.f * gather, 0));
        beam->SetVisible(t < kSealBreak);
        for (std::size_t i = 0; i < kPeaches.size(); ++i)
        {
            auto* peach = PlacedActor(kPeaches[i]).Resolve();
            auto* halo = peach ? peach->GetComponent<toy::PointLightComponent>() : nullptr;
            if (!halo)
            {
                toy::LogError("Village: missing peach light %s", kPeaches[i]);
                RequestChange("Title");
                return;
            }
            const float lift = std::clamp((t - .25f * i) / 1.2f, 0.f, 1.f);
            const float angle = 2.094395f * i + .8f * t;
            const float scale = lift * gather;
            const Vector3 orbit(1.48f * std::sin(angle), 1.18f * std::cos(angle) - .32f, .65f);
            peach->SetPosition(crest + orbit * scale + Vector3(0, -1.65f, 1.6f) * (1.f - lift));
            peach->SetScale(.76f * scale);
            peach->GetComponent<toy::MeshComponent>()->SetVisible(scale > 0.f);
            halo->SetEnabled(scale > 0.f);
            halo->SetIntensity(4.f * scale);
        }
        light->SetIntensity(4.f + 12.f * (1.f - gather));
    }
    if (t >= kSealBreak && previous < kRiseEnd)
    {
        if (previous < kSealBreak)
        {
            stele->GetComponent<toy::MeshComponent>()->SetVisible(true);
            const auto focus = mStelePosition + Vector3(0, 1.68f, 0);
            camera->RetargetTemporaryView(mNightView, focus + Vector3(0, .35f, 5.f), focus, 2.8f);
            light->SetLocalOffset(Vector3(0, 3, 4));
        }
        const float u = std::min(1.f, (t - kSealBreak) / (kRiseEnd - kSealBreak));
        const float rise = u * u * (3.f - 2.f * u);
        stele->SetPosition(mStelePosition - Vector3(0, 3.8f * (1.f - rise), 0));
        light->SetIntensity(3.f + 13.f * std::max(0.f, 1.f - u * 6.f));
    }
    if (previous < kReturnView && t >= kReturnView)
    {
        GetPostEffect().SetPostEffectOverride(std::nullopt);
        mPlayer->SetVisible(true);
        camera->ReturnTemporaryView(mNightView, .75f);
    }
    const auto state = camera->UpdateTemporaryView(mNightView, dt);
    if (state == toy::CameraManager::ViewState::Restored || state == toy::CameraManager::ViewState::Inactive)
    {
        mNightView = 0;
        mPlayer->SetVisible(true);
        GetPostEffect().SetPostEffectOverride(std::nullopt);
        EmitSignal("OniTaiji.SteleRevealed");
    }
}

void VillageScene::ShowOath(bool past)
{
    mPlayer->SetVisible(!past);
    PlacedPrefab("OathStele").Resolve()->SetVisible(!past);
    auto* shrine = PlacedActor("PeachShrine").Resolve();
    shrine->GetComponent<toy::PointLightComponent>()->SetEnabled(!past);
    if (past)
    {
        toy::PostEffectDesc memory{};
        memory.stage0 = {.type = toy::PostEffectType::Sepia, .intensity = .8f};
        GetPostEffect().SetPostEffectOverride(memory);
    }
    else
    {
        GetPostEffect().SetPostEffectOverride(std::nullopt);
    }
}

void VillageScene::PlayOath(const std::string& scenario)
{
    const auto master = PlacedPrefab("YoungMaster");
    const auto oni = PlacedPrefab("Rasetsumaru");
    const auto* eye = FindMarker("OathMaster");
    auto* shrine = PlacedActor("PeachShrine").Resolve();
    if (!mPlayer || !Dialogue() || !eye || !master.Resolve() || !oni.Resolve() ||
        !PlacedPrefab("YoungGrandfather").Resolve() || !PlacedPrefab("YoungGrandmother").Resolve() ||
        !PlacedPrefab("OathStele").Resolve() || !shrine || !shrine->GetComponent<toy::PointLightComponent>())
    {
        toy::LogError("Village: missing oath cast or shrine");
        RequestChange("Title");
        return;
    }
    // 最後の師匠の表情を暗転まで保つ。
    const auto focus = master.Resolve()->GetPosition() + Vector3(0, 2.4f, 0);
    auto hold = [this, position = eye->position, focus]
    {
        mNightView = GetApp()->GetCameraManager()->BeginTemporaryView(position, focus, 0.f);
        if (!mNightView)
        {
            RequestChange("Title");
        }
    };
    if (!Dialogue()->Play(scenario, {"YoungMaster", master}, {"Rasetsumaru", oni}, hold, {.duration = 0.f}))
    {
        toy::LogError("Village: cannot play %s", scenario.c_str());
        RequestChange("Title");
        return;
    }
    ShowOath(true);
}

void VillageScene::UpdateRun(float dt)
{
    auto* dog = PlacedPrefab(kDog).Resolve();
    auto* camera = GetApp()->GetCameraManager();
    if (!dog)
    {
        RequestChange("Title");
        return;
    }
    if (mWaypoint == kRoute.size())
    {
        const auto state = camera->UpdateTemporaryView(mRunView, dt);
        if (state == toy::CameraManager::ViewState::Restored || state == toy::CameraManager::ViewState::Inactive)
        {
            mRunView = 0;
            EmitSignal("OniTaiji.BeyondShrine");
        }
        return;
    }

    const auto* marker = FindMarker(kRoute[mWaypoint]);
    if (!marker)
    {
        toy::LogError("Village: missing marker %s", kRoute[mWaypoint]);
        RequestChange("Title");
        return;
    }
    // 石灯籠の内側を抜け、祠の右手から裏へ。最後は屋根の陰に隠れる。
    constexpr float kRunSpeed{6.f};
    const auto origin = dog->GetPosition();
    const auto delta = marker->position - origin;
    const float distance = delta.Length();
    const float step = kRunSpeed * dt;
    toy::kit::FaceTowardPointXZ(*dog, marker->position);
    dog->SetPosition(distance <= step ? marker->position : origin + delta * (step / distance));
    const auto focus = dog->GetPosition() + Vector3(0, 1, 0);
    const Vector3 eye(0, 5.6f, std::max(-12.f, focus.z + 7.f));
    if (!mRunView)
    {
        dog->CrossFadeAnimation(mRunClip, .12f);
        mRunView = camera->BeginTemporaryView(eye, focus, 0.f);
    }
    else
    {
        camera->RetargetTemporaryView(mRunView, eye, focus, 0.f);
    }
    camera->UpdateTemporaryView(mRunView, dt);
    if (distance <= step)
    {
        ++mWaypoint;
        if (mWaypoint == kRoute.size())
        {
            camera->ReturnTemporaryView(mRunView, .65f);
        }
    }
}

void VillageScene::UnloadScene()
{
    if (mNightView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mNightView);
    }
    if (mRunView)
    {
        GetApp()->GetCameraManager()->CancelTemporaryView(mRunView);
    }
    FieldScene::UnloadScene();
}

} // namespace onitaiji
