#include "KitGameplay/Item/Inventory.h"
#include "Utils/Log.h"
#include "KitScene/IScene.h"
#include "KitCharacter/CharacterRuntime.h"
#include "KitScenario/Dialogue/DialogueController.h"
#include "KitUI/HUD/HudWidgets.h"
#include "Graphics/Sprite/TextSpriteComponent.h"
#include "KitWorld/Prefab/Prefab.h"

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
    if (mPendingInteraction)
    {
        return;
    }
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
    if (spec.IsCollect())
    {
        throw std::invalid_argument("NPC cannot collect itself");
    }
    if (target.empty())
    {
        return;
    }
    auto* body = dynamic_cast<Character*>(&npc);
    if (!body)
    {
        return;
    }
    BindPlacement(npc, target, spec, {}, {body->DefinitionId(), npc.GetTargetHandle().InstanceId(), {}, target});
}

void IScene::BindPlacement(Prefab& body, const std::string& target, const InteractionSpec& spec,
                           const std::string& type, EventSource source)
{
    RegisterInteraction(body, {
        .radius = spec.radius,
        .prompt = spec.prompt,
        .available = [this, target, spec, type] {
            const auto* phase = mPhases.State();
            if (mPendingInteraction || !(phase ? phase->InteractionEnabled(target, spec, type) : spec.enabled))
            {
                return false;
            }
            if (phase && !spec.IsCollect())
            {
                for (const auto& route : phase->transitions)
                {
                    if (!route.objective.empty() && route.when.event == spec.signal
                        && route.when.filter == EventPayload{{"placementId", target}}
                        && mPhases.Objectives().at(route.objective).Complete())
                    {
                        return false;
                    }
                }
            }
            if (mDialogue && mDialogue->IsPlaying())
            {
                return false;
            }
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
                    || mCollected.contains(target))
                {
                    return;
                }
                const auto& collector = player->GetBody().DefinitionId();
                if (collector.empty())
                {
                    return;
                }
                EventEmissionDesc emission{spec.signal, {{"itemId", spec.itemId}, {"collectorId", collector}}};
                auto drop = mDropSources.find(target);
                if (drop != mDropSources.end())
                {
                    emission.payload.emplace("dropId", drop->second);
                }
                auto event = mEvents->Registry().Make(std::move(emission), source);
                if (!mInventory || !mInventory->Catalog().Find(spec.itemId))
                {
                    toy::LogError("Missing inventory or item: %s", spec.itemId.c_str());
                    return;
                }
                if (!mInventory->Add(spec.itemId))
                {
                    mFullHint = 1.5f;
                    EmitSignal(Events::Inventory::Full, {{"itemId", spec.itemId}});
                    return;
                }
                mFullHint = 0;
                mCollected.insert(target);
                if (drop != mDropSources.end())
                {
                    --mDropProgress.at(drop->second).available;
                }
                auto object = std::move(it->second);
                mCollectibles.erase(it);
                object->Despawn();
                object.reset();
                mEvents->EmitSignal(std::move(event));
                EmitSignal(Events::Inventory::Changed,
                           {{"itemId", spec.itemId}, {"count", std::int64_t(mInventory->Count(spec.itemId))}});
            }
            else
            {
                mEvents->EmitSignal(spec.signal, {{"placementId", target}}, source);
            }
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
    mNeedsDialogueBox = true;
    ConnectSlot(slot.signal, [this, slot, filter, phase = std::move(phase)](const Event& event) {
        auto* dialogue = Dialogue();
        if (!dialogue)
        {
            return;
        }
        if ((!phase.empty() && phase != mPhases.Current()) || dialogue->IsPlaying()
            || !mPendingInteraction || event.source.instanceId != mPendingInteraction
            || !filter.Matches(event))
        {
            return;
        }
        const auto npc = mCharacters.PlacedNPC(slot.target);
        auto* player = mCharacters.Player();
        const auto* body = npc.Resolve();
        if (!player || !player->IsActive() || player->IsDefeated() || !body || !body->IsActive()
            || body->IsDefeated() || npc.InstanceId() != event.source.instanceId)
        {
            return;
        }
        if (dialogue->Play(slot.scenario, {slot.playerRole, player->GetTargetHandle()}, {slot.target, npc}))
        {
            mDialogueSpeaker = npc;
            mCharacters.SetNPCDialogue(npc.Resolve(), true);
            SyncPlayerDialogue();
        }
    });
}

void IScene::SyncStandardHud(const HudLayoutDesc& layout)
{
    if (layout.Find(StandardHud::InteractionHint))
    {
        Hud().ShowTextWhen(StandardHud::InteractionHint, [this](TextSpriteComponent& text) {
            if (mFullHint > 0)
            {
                text.SetText("これ以上持てません");
                return true;
            }
            const auto* interaction = mInteractions.Hint(mCharacters.Player());
            if (!interaction || interaction->prompt.empty())
            {
                return false;
            }
            text.SetText("［" + ButtonLabel(InputAction::Confirm) + "］" + interaction->prompt);
            return true;
        });
    }
    else
    {
        mHud.textConditions.erase(StandardHud::InteractionHint);
        mInteractions.Hint(nullptr);
    }

    // 編集時の削除・再追加では Actor を再利用し、再生中の会話だけを止める。
    mDialogueVisibleInLayout = layout.Find(StandardHud::DialogueBox) != nullptr;
    if (!mDialogueVisibleInLayout)
    {
        if (mDialogue)
        {
            mDialogue->SetCaption({});
        }
        if (mDialogue && mDialogue->IsPlaying())
        {
            mDialogue->Cancel();
            SyncPlayerDialogue();
        }
        return;
    }
    if (mDialogue)
    {
        return;
    }

    MessageBoxActor::Desc box;
    auto choices = StandardUI::Menu();
    const auto* scene = GetSceneLayoutDesc();
    const auto* style = scene && scene->dialogueStyle ? &*scene->dialogueStyle : nullptr;
    box.font = StandardFont(style ? style->fontSize : 24);
    if (style)
    {
        choices.layout.size.x = style->choiceWidth;
    }
    box.pauseGame = true;
    box.allowCancel = false;
    auto* message = CreateHudMessageBox(StandardHud::DialogueBox, box);
    message->SetKeepEnvironmentRunning(true);
    choices.font = box.font;
    choices.allowCancel = false;
    choices.pauseGame = true;
    auto* list = CreateActor<ChoiceListActor>(choices);
    list->SetKeepEnvironmentRunning(true);
    message->AttachChoiceList(list);
    auto* shot = CreateActor<DialogueShot>();
    DialogueController::Display display{
        ScenarioPlayer::MessageBox(*message), [message] { message->Hide(); }, true, message};
    mDialogue = std::make_unique<DialogueController>(*this, *shot, std::move(display));
}

} // namespace toy::kit
