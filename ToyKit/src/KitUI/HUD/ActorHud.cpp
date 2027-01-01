#include "KitUI/HUD/ActorHud.h"
#include "KitUI/HUD/HudWidgets.h"
#include "HudWidgetBinding.h"
#include "KitCharacter/Character.h"
#include "Graphics/Billboard/TextBillboardComponent.h"
#include "Asset/AssetManager.h"

namespace toy::kit {
namespace {

// 位置は本体の後、状態は変更通知の時点で反映する。
class NameBoardActor final : public Actor
{
public:
    NameBoardActor(Application* app, Prefab& body, const NameBoardDesc& style)
        : Actor(app), mTarget(body.GetTargetHandle()), mOwner(body.GetActorHandle()),
          mName(style.name), mHeight(style.height)
    {
    }

    void Observe(Prefab& body, bool showHp, ActorHud::Reader read)
    {
        const auto self = GetHandle();
        auto* character = dynamic_cast<Character*>(&body);
        if (showHp && read)
        {
            mRead = std::move(read);
        }
        else if (showHp && character)
        {
            mStatus = character->OnStatusChanged().Subscribe([self](const auto& status)
            {
                if (auto* actor = static_cast<NameBoardActor*>(self.Resolve()))
                {
                    actor->SetStatus(status);
                }
            });
        }
        if (!mRead)
        {
            SetStatus(showHp && character ? character->GetStatus() : std::nullopt);
        }
        if (character)
        {
            mBodyVisible = character->IsVisible();
            mVisibility = character->OnVisibilityChanged().Subscribe([self](bool visible)
            {
                if (auto* actor = static_cast<NameBoardActor*>(self.Resolve()))
                {
                    auto* target = actor->mTarget.Resolve();
                    actor->mBodyVisible = visible && target && target->IsActive();
                    actor->Sync(actor->mVisible);
                }
            });
        }
        mSpawn = body.OnSpawned().Subscribe([self](const LifecycleEvent&)
        {
            if (auto* actor = static_cast<NameBoardActor*>(self.Resolve()))
            {
                actor->mBodyVisible = true;
                actor->Sync(actor->mVisible);
            }
        });
    }

    bool Sync(bool visible)
    {
        mVisible = visible;
        auto* body = mTarget.Resolve();
        if (!body || !mOwner.Resolve() || body->IsDespawned())
        {
            return false;
        }
        GetComponent<TextBillboardComponent>()->SetVisible(visible && mBodyVisible &&
            (body->IsActive() || body->GetLifecycleState() == LifecycleState::Dying));
        auto position = body->GetPosition();
        position.y += mHeight;
        SetPosition(position);
        if (mRead)
        {
            SetStatus(mRead());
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
    void SetStatus(const std::optional<CharacterStatus>& hp)
    {
        if (!mInitialized || mHp.has_value() != hp.has_value() ||
            (hp && (hp->hp != mHp->hp || hp->maxHp != mHp->maxHp)))
        {
            GetComponent<TextBillboardComponent>()->SetText(ActorHud::NameText(mName, hp));
            mHp = hp;
            mInitialized = true;
        }
    }

    TargetHandle mTarget;
    ActorHandle mOwner;
    std::string mName;
    float mHeight{};
    ActorHud::Reader mRead;
    bool mBodyVisible{true};
    bool mVisible{};
    bool mInitialized{};
    std::optional<CharacterStatus> mHp;
    std::shared_ptr<void> mStatus, mVisibility, mSpawn;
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
        Remove(it->second.id);
    }
    const auto id = ++mNext;
    const auto registration = mBindings.BindGauge(slot, [this, read = std::move(read), caption = std::move(caption)](HudGauge& gauge, const Vector3&)
    {
        ApplyHealth(gauge, read(), caption);
    }, [this, id, visible = std::move(visible)]
    {
        return IsVisible(id) && (!visible || visible());
    });
    mSlots.emplace(std::move(slot), Slot{id, registration});
    mVisibility.emplace(id, true);
    return id;
}

ActorHud::Id ActorHud::Track(Prefab& body, const NameBoardDesc& style, Reader read)
{
    auto* owner = body.GetActorHandle().Resolve();
    if (!owner || body.IsDespawned() || style.name.empty())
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
    board->SetColor(style.color);
    board->SetBlackOutline(style.outline);
    board->SetDistanceFade(style.maxDistance, style.fadeDistance, style.useSceneDistance);
    actor->Observe(body, style.showHp, std::move(read));
    actor->Sync(mVisible);
    return id;
}

void ActorHud::Collect()
{
    std::erase_if(mBoards, [this](const auto& entry)
    {
        if (entry.second.Resolve())
        {
            return false;
        }
        mVisibility.erase(entry.first);
        return true;
    });
}

void ActorHud::SetAllVisible(bool visible)
{
    mVisible = visible;
    Update();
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
        if (auto board = mBoards.find(id); board != mBoards.end())
        {
            if (auto* actor = static_cast<NameBoardActor*>(board->second.Resolve()))
            {
                actor->Sync(mVisible && visible);
            }
        }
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
        if (it->second.id == id)
        {
            mBindings.UnbindGauge(it->first, it->second.registration);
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
