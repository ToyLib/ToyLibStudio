#include "KitUI/HUD/ActorHud.h"
#include "KitUI/HUD/HudWidgets.h"
#include "KitCharacter/Character.h"
#include "Graphics/Billboard/TextBillboardComponent.h"
#include "Asset/AssetManager.h"

namespace toy::kit {

ActorHud::~ActorHud()
{
    Clear();
}

std::string ActorHud::NameText(const std::string& name, const std::optional<CharacterStatus>& status)
{
    if (!status)
    {
        return name;
    }
    return name + "  HP " + std::to_string(status->hp) + "/" + std::to_string(status->maxHp);
}

bool ActorHud::ApplyHealth(HudGauge& gauge, const std::optional<CharacterStatus>& status, const Caption& caption)
{
    if (!status)
    {
        return false;
    }
    if (caption)
    {
        gauge.SetRatio(status->maxHp > 0 ? float(status->hp) / status->maxHp : 0.f);
        gauge.SetText(caption(*status));
    }
    else
    {
        gauge.SetValue(status->hp, status->maxHp);
    }
    return true;
}

ActorHud::Id ActorHud::BindHealth(std::string slot, Reader read, HudBindings::Visible visible, Caption caption)
{
    if (auto it = mSlots.find(slot); it != mSlots.end())
    {
        Remove(it->second);
    }
    const auto id = ++mNext;
    mBindings.BindGauge(slot, [read = std::move(read), caption = std::move(caption)](HudGauge& gauge, const Vector3&)
    {
        ApplyHealth(gauge, read(), caption);
    });
    mBindings.ShowGaugeWhen(slot, [this, id, visible = std::move(visible)]
    {
        return IsVisible(id) && (!visible || visible());
    });
    mSlots.emplace(std::move(slot), id);
    mVisibility.emplace(id, true);
    return id;
}

ActorHud::Id ActorHud::Track(Character& body, const CharacterCreateInfo& style)
{
    const auto owner = body.GetActorHandle();
    auto* app = owner.Resolve()->GetApp();
    auto* assets = app->GetAssetManager();
    const auto [mount, path] = assets->SplitPath(style.fontPath);
    auto font = assets->GetFont(mount, path, style.fontSize);
    // 本体のスケールから独立したワールド座標で描画する。
    auto* actor = app->GetActorManager()->Create<Actor>();
    const auto id = ++mNext;
    mBoards.emplace(id, Board{body.GetTargetHandle(), owner, actor->GetHandle(), style.displayName,
                             style.nameYOffset, style.showHpOnNameBoard});
    mVisibility.emplace(id, true);
    auto* board = actor->CreateComponent<TextBillboardComponent>(101);
    board->SetFont(font);
    board->SetScale(0.01f);
    board->SetColor(style.nameColor);
    board->SetBlackOutline(style.nameOutline);
    board->SetDistanceFade(style.nameMaxDistance, style.nameFadeDistance, style.useSceneNameBoard);
    board->SetVisible(false);
    return id;
}

void ActorHud::Update()
{
    for (auto it = mBoards.begin(); it != mBoards.end();)
    {
        const auto& [id, entry] = *it++;
        auto* actor = entry.actor.Resolve();
        auto* body = static_cast<Character*>(entry.target.Resolve());
        if (!actor || !body || !entry.owner.Resolve() || body->IsDespawned())
        {
            Remove(id);
            continue;
        }
        auto* board = actor->GetComponent<TextBillboardComponent>();
        const auto state = body->GetLifecycleState();
        board->SetVisible(IsVisible(id) && body->IsVisible() &&
                          (body->IsActive() || state == LifecycleState::Dying));
        auto position = body->GetPosition();
        position.y += entry.height;
        actor->SetPosition(position);
        board->SetText(NameText(entry.name, entry.showHp ? body->GetStatus() : std::nullopt));
    }
}

bool ActorHud::IsVisible(Id id) const
{
    const auto it = mVisibility.find(id);
    return mVisible && it != mVisibility.end() && it->second;
}

void ActorHud::SetVisible(Id id, bool visible)
{
    if (auto it = mVisibility.find(id); it != mVisibility.end())
    {
        it->second = visible;
    }
}

void ActorHud::Remove(Id id)
{
    mVisibility.erase(id);
    if (auto node = mBoards.extract(id))
    {
        if (auto* actor = node.mapped().actor.Resolve())
        {
            actor->DestroyActor();
        }
        return;
    }
    for (auto it = mSlots.begin(); it != mSlots.end(); ++it)
    {
        if (it->second == id)
        {
            mBindings.values.erase(it->first);
            mBindings.ShowGaugeWhen(it->first, [] { return false; });
            mSlots.erase(it);
            return;
        }
    }
}

void ActorHud::Clear()
{
    while (!mVisibility.empty())
    {
        Remove(mVisibility.begin()->first);
    }
    mVisible = true;
}

} // namespace toy::kit
