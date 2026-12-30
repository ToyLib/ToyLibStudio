#include "StoryScene.h"
#include "Graphics/Light/PointLightComponent.h"
#include <algorithm>
#include "Asset/AssetManager.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "KitScenario/DialogueController.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "TitleScene.h"
#include "Guardians.h"
#include "KitCharacter/Definition/CharacterCatalog.h"
#include "KitScene/CastActor.h"
#include "Utils/Log.h"

namespace onitaiji
{

void StoryScene::DefineUI()
{
    // 準備失敗と PhaseStart での再生失敗はどちらもタイトルへ戻す。
    const auto returnToTitle = [this]
    {
        RequestChange(TitleScene::SceneID);
    };
    if (!SetupStagedDialogue(returnToTitle))
    {
        returnToTitle();
    }
}

bool EndingScene::ApplyScenarioEnvironment(const std::string& id)
{
    if (!StoryScene::ApplyScenarioEnvironment(id))
    {
        return false;
    }
    if (id == "Apology")
    {
        mLightTime = 0.f;
        UpdateUnderlight(0.f);
    }
    return true;
}

void EndingScene::UpdateUnderlight(float deltaTime)
{
    constexpr float kDuration{0.4f};
    auto* environment = GetEnvironment();
    if (!environment || environment->PresetID() != "Apology" || mLightTime >= kDuration)
    {
        return;
    }
    mLightTime = std::min(mLightTime + deltaTime, kDuration);
    const float t = mLightTime / kDuration;
    const float weight = t * t * (3.f - 2.f * t);
    auto& runtime = environment->Runtime();
    const auto& lights = runtime.Settings().lighting.localLights;
    for (size_t i = 0; i < lights.size(); ++i)
    {
        auto* light = runtime.Light(i);
        if (!light)
        {
            continue;
        }
        if (lights[i].name == "MasterUnderlight")
        {
            light->SetIntensity(lights[i].intensity * weight);
        }
        else if (lights[i].name == "Moonlight")
        {
            light->SetIntensity(lights[i].intensity * (1.f - 0.65f * weight));
        }
    }
}

void EndingScene::UpdatePaused(float deltaTime)
{
    // 台詞の表示中は通常の更新が止まる。
    UpdateUnderlight(deltaTime);
}

void EndingScene::Update(float deltaTime)
{
    UpdateUnderlight(deltaTime);
    constexpr float kFadeOut{0.8f};
    constexpr float kSilence{1.5f};
    constexpr float kFadeIn{1.f};
    auto* renderer = GetApp()->GetRenderer();
    if (Phases().Current() == "ActEnd")
    {
        UpdateActEnd(deltaTime);
    }
    else if (Phases().Current() == "Blackout")
    {
        mBlackoutTime += deltaTime;
        if (renderer)
        {
            renderer->SetFade(mBlackoutTime / kFadeOut);
        }
        if (mBlackoutTime >= kFadeOut + kSilence)
        {
            EmitSignal("OniTaiji.Nightfall");
        }
    }
    else if (Phases().Current() == "Night" && mNightTime < kFadeIn)
    {
        if (!mNightReady)
        {
            // 暗転中に配役と照明を切り替え、台詞が始まる前から師匠を映す。
            auto* master = PlacedPrefab("Master").Resolve();
            const auto* eye = FindMarker("MasterCloseUp");
            const auto target = master ? master->FindMarkerWorldPosition("Camera") : std::nullopt;
            if (!eye || !target || !ApplyScenarioEnvironment("Moonlight") || !UseFixedCamera(eye->position, *target))
            {
                RequestChange(TitleScene::SceneID);
                return;
            }
            SetPhaseScenarioPlayer([this](const std::string& scenario)
            {
                if (!Dialogue() || !Dialogue()->PlaySolo(scenario, {"Master", PlacedPrefab("Master")}))
                {
                    RequestChange(TitleScene::SceneID);
                }
            });
            mNightReady = true;
        }
        mNightTime += deltaTime;
        if (renderer)
        {
            renderer->SetFade(1.f - mNightTime / kFadeIn);
        }
    }
}

void EndingScene::UpdateActEnd(float deltaTime)
{
    constexpr float kFadeOut{0.9f};
    constexpr float kPause{0.5f};
    constexpr float kReveal{0.8f};
    constexpr float kHold{2.5f};
    mActEndTime += deltaTime;
    auto* renderer = GetApp()->GetRenderer();
    if (renderer)
    {
        if (mActEndTime < kFadeOut)
        {
            renderer->SetFade(mActEndTime / kFadeOut);
            return;
        }

        // 暗転中に黒地と文字を重ね、タイトルへのフェード中も夜景を隠す。
        if (!mBackdrop)
        {
            auto* card = CreateActor<toy::Actor>();
            mBackdrop = card->CreateComponent<toy::SpriteComponent>(200);
            mBackdrop->SetTexture(GetApp()->GetAssetManager()->GetWhite1x1Texture());
            mBackdrop->SetIsTopLeft(false);
            mBackdrop->SetColor(Vector3{});
            auto* caption = card->CreateComponent<toy::TextSpriteComponent>(201);
            caption->SetFont(StandardFont(52));
            caption->SetIsTopLeft(false);
            caption->SetColor(Vector3{1.f, .96f, .85f});
            caption->SetText("第一幕　鬼退治　完");
        }
        const auto ui = renderer->GetUIScaleInfo();
        mBackdrop->GetOwner()->SetPosition(Vector3{ui.virtualW * .5f, ui.virtualH * .5f, 0.f});
        if (ui.scale > 0.f)
        {
            mBackdrop->SetScale(ui.screenW / ui.scale, ui.screenH / ui.scale);
        }
        renderer->SetFade(1.f - (mActEndTime - kFadeOut - kPause) / kReveal);
    }
    if (mActEndTime >= kFadeOut + kPause + kReveal + kHold)
    {
        EmitSignal("OniTaiji.ActFinished");
    }
}

void EndingScene::DefineWorld()
{
    // 決戦時の残り HP に関係なく、三人とも入力や戦闘 AI のない演者として迎える。
    for (const auto& guardian : kGuardians)
    {
        RegisterNPC(guardian.companion, [this, id = guardian.companion](
            toy::Application* app, const Vector3& position, toy::kit::Prefab*) -> std::unique_ptr<toy::kit::IAgent>
        {
            try
            {
                const auto data = toy::kit::character::ReadCharacterAsset(Paths(), toy::kit::DefinitionPaths::Character(id));
                if (!toy::kit::character::ValidCharacterModel(*app, data))
                {
                    return nullptr;
                }
                auto desc = toy::kit::character::MakeNPCCreateInfo(data);
                desc.displayName.clear();
                return std::make_unique<toy::kit::CastActor>(app, desc, position);
            }
            catch (const std::exception& error)
            {
                // 仲間の表示に失敗しても、台詞と帰還は最後まで進める。
                toy::LogError("Ending: %s: %s", id, error.what());
                return nullptr;
            }
        });
    }
}

} // namespace onitaiji
