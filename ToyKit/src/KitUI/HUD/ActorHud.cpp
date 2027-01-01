#include "KitUI/HUD/ActorHud.h"
#include "KitUI/HUD/HudWidgets.h"
#include "HudWidgetBinding.h"
#include "KitCharacter/Character.h"
#include "Graphics/Billboard/TextBillboardComponent.h"
#include "Asset/AssetManager.h"

namespace toy::kit {
namespace {

// Scene の Tick 後に本体が移動するため、本体より後の Actor 更新でも同期する。
class NameBoardActor final : public Actor
{
public:
    NameBoardActor(Application* app, Character& body, const CharacterCreateInfo& style)
        : Actor(app), mTarget(body.GetTargetHandle()), mOwner(body.GetActorHandle()),
          mName(style.displayName), mHeight(style.nameYOffset), mShowHp(style.showHpOnNameBoard)
    {
    }

    bool Sync(bool visible)
    {
        mVisible = visible;
        auto* body = static_cast<Character*>(mTarget.Resolve());
        if (!body || !mOwner.Resolve() || body->IsDespawned())
        {
            return false;
        }
        auto* board = GetComponent<TextBillboardComponent>();
        board->SetVisible(visible && body->IsVisible() &&
                          (body->IsActive() || body->GetLifecycleState() == LifecycleState::Dying));
        auto position = body->GetPosition();
        position.y += mHeight;
        SetPosition(position);
        const auto hp = mShowHp ? body->GetStatus() : std::nullopt;
        if (!mInitialized || mHp.has_value() != hp.has_value() ||
            (hp && (hp->hp != mHp->hp || hp->maxHp != mHp->maxHp)))
        {
            board->SetText(ActorHud::NameText(mName, hp));
            mHp = hp;
            mInitialized = true;
        }
        return true;
    }

    void OnUpdate(float) override
    {
        if (!Sync(mVisible))
        {
            DestroyActor();
        }
    }

private:
    TargetHandle mTarget;
    ActorHandle mOwner;
    std::string mName;
    float mHeight{};
    bool mShowHp{};
    bool mVisible{};
    bool mInitialized{};
    std::optional<CharacterStatus> mHp;
};

} // namespace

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

std::string ActorHud::HealthText(const std::string& name, const CharacterStatus& hp)
{
    return name + "  " + std::to_string(hp.hp) + " / " + std::to_string(hp.maxHp);
}

bool ActorHud::ApplyHealth(HudGauge& gauge, const std::optional<CharacterStatus>& status, const Caption& caption) const
{
    if (!mVisible || !status)
    {
        return false;
    }
    if (caption)
    {
        gauge.SetRatio(detail::GaugeState::ValueRatio(status->hp, status->maxHp));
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
    mBindings.BindGauge(slot, [this, read = std::move(read), caption = std::move(caption)](HudGauge& gauge, const Vector3&)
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
    auto* owner = body.GetActorHandle().Resolve();
    if (!owner || body.IsDespawned() || style.displayName.empty())
    {
        return {};
    }
    auto* app = owner->GetApp();
    auto* assets = app->GetAssetManager();
    const auto [mount, path] = assets->SplitPath(style.fontPath);
    auto font = assets->GetFont(mount, path, style.fontSize);
    // 本体のスケールから独立したワールド座標で描画する。
    auto* actor = app->GetActorManager()->Create<NameBoardActor>(body, style);
    const auto id = ++mNext;
    mBoards.emplace(id, actor->GetHandle());
    mVisibility.emplace(id, true);
    auto* board = actor->CreateComponent<TextBillboardComponent>(101);
    board->SetFont(font);
    board->SetScale(0.01f);
    board->SetColor(style.nameColor);
    board->SetBlackOutline(style.nameOutline);
    board->SetDistanceFade(style.nameMaxDistance, style.nameFadeDistance, style.useSceneNameBoard);
    actor->Sync(mVisible);
    return id;
}

void ActorHud::Update()
{
    for (auto it = mBoards.begin(); it != mBoards.end();)
    {
        const auto& [id, entry] = *it++;
        auto* actor = static_cast<NameBoardActor*>(entry.Resolve());
        if (!actor || !actor->Sync(IsVisible(id)))
        {
            Remove(id);
        }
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
        if (auto* actor = node.mapped().Resolve())
        {
            actor->DestroyActor();
        }
        return;
    }
    for (auto it = mSlots.begin(); it != mSlots.end(); ++it)
    {
        if (it->second == id)
        {
            mBindings.UnbindGauge(it->first);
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
