#include "Utils/Log.h"
#include "KitScene/IScene.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitScenario/DialogueController.h"
#include "KitUI/HUD/HudWidgets.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "KitPrefab/Prefab.h"

namespace toy::kit {

void IScene::ProcessPlayerInput(const InputState& input, bool interactPressed)
{
    if (!mApp)
    {
        return;
    }
    if (auto* ui = mApp->GetUIStack(); ui && ui->IsGamePaused())
    {
        return;
    }
    // 決定したフレームの入力をジャンプなどへ重ねて渡さない。
    if (interactPressed && mInteractions.TryInteract(mCharacters.Player()))
    {
        SyncPlayerDialogue();
        return;
    }
    SyncPlayerDialogue();
    mCharacters.ProcessPlayerInput(input);
}

void IScene::BindInteraction(Prefab& npc, const std::string& target, const InteractionSpec& spec,
                             const std::string& phase)
{
    RegisterTalk(npc, {
        .scenario = spec.talk.scenario,
        .playerRole = spec.talk.playerRole,
        .npcRole = target,
        .radius = spec.radius,
        .prompt = "［" + ButtonLabel(toy::Button::A) + "］" + spec.prompt,
        .available = [this, phase, grounded = spec.requireGrounded] {
            auto* player = PlayerRuntime();
            return (phase.empty() || mPhases.Current() == phase) && player && player->GetBody().IsMovable()
                && (!grounded || player->GetBody().IsGrounded());
        }
    });
}

void IScene::RegisterNPCInteraction(std::string type, InteractionDesc desc)
{
    mNPCInteractions.insert_or_assign(std::move(type), [this, desc = std::move(desc)](Prefab& npc) {
        RegisterInteraction(npc, desc);
    });
}

void IScene::RegisterNPCTalk(std::string type, NPCTalkDesc desc)
{
    if (desc.npcRole.empty())
    {
        desc.npcRole = type;
    }
    mNPCInteractions.insert_or_assign(std::move(type), [this, desc = std::move(desc)](Prefab& npc) {
        RegisterTalk(npc, desc);
    });
}

void IScene::RegisterTalk(Prefab& target, NPCTalkDesc desc)
{
    if (desc.scenario.empty() || desc.playerRole.empty() || desc.npcRole.empty() || desc.playerRole == desc.npcRole)
    {
        toy::LogError("Scene %s: talk requires a scenario and two distinct roles", GetSceneID());
        return;
    }
    mPendingTalks.emplace_back(target.GetTargetHandle(), std::move(desc));
}

// NPC 配置後に DefineUI が作った会話枠を一度だけ解決する。
void IScene::BindTalks()
{
    for (auto& [target, desc] : mPendingTalks)
    {
        auto* body = target.Resolve();
        if (!body)
        {
            continue;
        }
        DialogueController* dialogue = nullptr;
        for (const auto& [id, controller] : mDialogues)
        {
            if (!desc.dialogue.empty() && desc.dialogue != id)
            {
                continue;
            }
            if (dialogue)
            {
                dialogue = nullptr;
                break;
            }
            dialogue = controller.get();
        }
        if (!dialogue)
        {
            toy::LogError("Scene %s [%s]: missing or ambiguous dialogue '%s'", GetSceneID(),
                    desc.scenario.c_str(), desc.dialogue.c_str());
            continue;
        }
        if (!dialogue->Supports(desc.scenario))
        {
            continue;
        }
        RegisterInteraction(*body, {
            .radius = desc.radius,
            .prompt = std::move(desc.prompt),
            .available = [dialogue, condition = std::move(desc.available)] {
                return !dialogue->IsPlaying() && (!condition || condition());
            },
            .onInteract = [this, dialogue, npc = target, talk = std::move(desc)] {
                if (auto* player = mCharacters.Player())
                {
                    dialogue->Play(talk.scenario, {talk.playerRole, player->GetTargetHandle()},
                                   {talk.npcRole, npc}, [this, npc, end = talk.onEnd]() {
                                       mCharacters.SetNPCDialogue(npc.Resolve(), false);
                                       if (end)
                                       {
                                           end();
                                       }
                                   });
                    if (dialogue->IsPlaying())
                    {
                        mCharacters.SetNPCDialogue(npc.Resolve(), true);
                    }
                }
            }
        });
    }
    mPendingTalks.clear();
}

void IScene::CreateInteractionHint(std::string id)
{
    Hud().ShowTextWhen(std::move(id), [this](TextSpriteComponent& text) {
        const auto* interaction = mInteractions.Hint(mCharacters.Player());
        if (!interaction || interaction->prompt.empty())
        {
            return false;
        }
        text.SetText(interaction->prompt);
        return true;
    });
}

TextSpriteComponent* IScene::CreateInteractionHint(std::string id, UIRect fallback, std::shared_ptr<TextFont> font)
{
    auto* owner = CreateActor<Actor>();
    return CreateHudText(*owner, Hud(), std::move(id), fallback, std::move(font), [this, owner] {
        const auto* interaction = mInteractions.Hint(mCharacters.Player());
        if (!interaction || interaction->prompt.empty())
        {
            return false;
        }
        owner->GetComponent<TextSpriteComponent>()->SetText(interaction->prompt);
        return true;
    });
}

DialogueController* IScene::CreateDialogue(std::string id, MessageBoxActor::Desc box,
                                           std::optional<ChoiceListActor::Desc> choices)
{
    if (const auto* layout = GetSceneLayoutDesc(); layout && layout->dialogueStyle)
    {
        const auto& style = *layout->dialogueStyle;
        if (!box.font) box.font = StandardFont(style.fontSize);
        if (choices) choices->layout.size.x = style.choiceWidth;
    }
    auto* shot = CreateActor<DialogueShot>();
    box.pauseGame = true;
    box.enableBToClose = false;
    auto* message = CreateHudMessageBox(id, box);
    message->SetKeepEnvironmentRunning(true);
    if (choices)
    {
        if (!choices->font)
        {
            choices->font = box.font;
        }
        choices->allowCancel = false;
        choices->pauseGame = true;
        auto* list = CreateActor<ChoiceListActor>(*choices);
        list->SetKeepEnvironmentRunning(true);
        message->AttachChoiceList(list);
    }
    DialogueController::Display display{
        ScenarioPlayer::MessageBox(*message), [message] { message->Hide(); }, choices.has_value()};
    auto& controller = mDialogues.emplace_back(std::move(id), std::make_unique<DialogueController>(
        *this, *shot, std::move(display)));
    return controller.second.get();
}

} // namespace toy::kit
