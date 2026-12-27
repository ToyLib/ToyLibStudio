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
    if (mPendingInteraction) return;
    if (interactPressed && mInteractions.TryInteract(mCharacters.Player()))
    {
        SyncPlayerDialogue();
        return;
    }
    SyncPlayerDialogue();
    mCharacters.ProcessPlayerInput(input);
}

void IScene::BindInteraction(Prefab& npc, const std::string& target, const InteractionSpec& spec)
{
    spec.Validate();
    if (spec.IsCollect()) throw std::invalid_argument("NPC cannot collect itself");
    if (target.empty()) return;
    auto* body = dynamic_cast<Character*>(&npc);
    if (!body) return;
    BindPlacement(npc, target, spec, {}, {body->DefinitionId(), npc.GetTargetHandle().InstanceId()});
}

void IScene::BindPlacement(Prefab& body, const std::string& target, const InteractionSpec& spec,
                           const std::string& type, EventSource source)
{
    RegisterInteraction(body, {
        .radius = spec.radius,
        .prompt = "［" + ButtonLabel(toy::Button::A) + "］" + spec.prompt,
        .available = [this, target, spec, type] {
            const auto* phase = mPhases.State();
            if (mPendingInteraction || !(phase ? phase->InteractionEnabled(target, spec, type) : spec.enabled)) return false;
            for (const auto& entry : mDialogues)
                if (entry.second->IsPlaying()) return false;
            auto* player = PlayerRuntime();
            return player && (!spec.IsCollect() || (!mCollected.contains(target) && !player->GetBody().DefinitionId().empty()))
                && player->GetBody().IsMovable()
                && (!spec.requireGrounded || player->GetBody().IsGrounded());
        },
        .onInteract = [this, source, target, spec, handle = body.GetTargetHandle()] {
            if (spec.IsCollect())
            {
                auto* player = PlayerRuntime();
                auto it = mCollectibles.find(target);
                if (!player || it == mCollectibles.end() || handle.Resolve() != it->second.get()
                    || mCollected.contains(target)) return;
                const auto& collector = player->GetBody().DefinitionId();
                if (collector.empty()) return;
                auto event = mEvents->Registry().Make({spec.signal, {{"itemId", spec.itemId}, {"collectorId", collector}}}, source);
                mCollected.insert(target);
                auto object = std::move(it->second);
                mCollectibles.erase(it);
                object->Despawn();
                object.reset();
                mEvents->EmitSignal(std::move(event));
            }
            else mEvents->EmitSignal(spec.signal, {{"placementId", target}}, source);
            mPendingInteraction = source.instanceId;
        }
    });
}

void IScene::RegisterNPCInteraction(std::string type, InteractionDesc desc)
{
    mNPCInteractions.insert_or_assign(std::move(type), [this, desc = std::move(desc)](Prefab& npc) {
        RegisterInteraction(npc, desc);
    });
}

void IScene::RegisterScenarioSlot(const PhaseScenario& slot, std::string phase)
{
    const auto filter = slot.SlotFilter();
    if (mDialogues.size() != 1 || !mDialogues.front().second->Supports(slot.scenario))
    {
        toy::LogError("Scene %s: missing or ambiguous dialogue for %s", GetSceneID(), slot.scenario.c_str());
        return;
    }
    auto* dialogue = mDialogues.front().second.get();
    ConnectSlot(slot.signal, [this, slot, filter, phase = std::move(phase), dialogue](const Event& event) {
        if ((!phase.empty() && phase != mPhases.Current()) || dialogue->IsPlaying()
            || !mPendingInteraction || event.source.instanceId != mPendingInteraction
            || !filter.Matches(event)) return;
        const auto npc = mCharacters.PlacedNPC(slot.target);
        auto* player = mCharacters.Player();
        const auto* body = npc.Resolve();
        if (!player || !player->IsActive() || player->IsDefeated() || !body || !body->IsActive()
            || body->IsDefeated() || npc.InstanceId() != event.source.instanceId) return;
        dialogue->Play(slot.scenario, {slot.playerRole, player->GetTargetHandle()}, {slot.target, npc},
            [this, npc] { mCharacters.SetNPCDialogue(npc.Resolve(), false); });
        if (dialogue->IsPlaying())
        {
            mCharacters.SetNPCDialogue(npc.Resolve(), true);
            SyncPlayerDialogue();
        }
    });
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
