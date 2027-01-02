#include "KitUI/HUD/ActorHud.h"
#include "KitUI/HUD/HudWidgets.h"
#include "HudWidgetBinding.h"
#include "KitCharacter/Character.h"
#include "Graphics/Billboard/TextBillboardComponent.h"
#include "Asset/AssetManager.h"
#include "Graphics/Sprite/GroundConformSpriteComponent.h"
#include <utility>

namespace toy::kit {
namespace {

// 位置は本体の後、状態は変更通知の時点で反映する。
class NameBoardActor final : public Actor
{
public:
    NameBoardActor(Application* app, Prefab& body, const NameBoardDesc& anchor, std::string styleId)
        : Actor(app), mTarget(body.GetTargetHandle()), mOwner(body.GetActorHandle()),
          mName(anchor.name), mHeight(anchor.height), mStyleId(std::move(styleId))
    {
    }

    void Apply(const HudNameBoards& boards, NameBoardDistance distance, bool visible)
    {
        const auto* style = boards.Find(mDefinition);
        if (!mStyleId.empty())
        {
            const auto it = boards.styles.find(mStyleId);
            style = it == boards.styles.end() ? nullptr : &it->second;
        }
        auto* board = GetComponent<TextBillboardComponent>();
        mVisible = visible;
        mEnabled = style != nullptr;
        if (!style)
        {
            board->SetVisible(false);
            board->SetFont({});
            board->SetText({});
            return;
        }
        auto* assets = GetApp()->GetAssetManager();
        const auto [mount, path] = assets->SplitPath(style->font);
        board->SetFont(assets->GetFont(mount, path, style->fontSize));
        board->SetColor(style->color);
        board->SetBlackOutline(style->outline);
        board->SetDistanceFade(distance.maxDistance, distance.fadeDistance);
        mShowHp = style->showHp;
        board->SetText(ActorHud::NameText(mName, mShowHp ? mHp : std::nullopt));
        Sync(mVisible);
    }

    void Observe(Prefab& body, ActorHud::Reader read)
    {
        const auto self = GetHandle();
        auto* character = dynamic_cast<Character*>(&body);
        if (read)
        {
            mRead = std::move(read);
        }
        else if (character)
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
            SetStatus(character ? character->GetStatus() : std::nullopt);
        }
        if (character)
        {
            mDefinition = character->DefinitionId();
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
        GetComponent<TextBillboardComponent>()->SetVisible(mEnabled && visible && mBodyVisible &&
            (body->IsActive() || body->GetLifecycleState() == LifecycleState::Dying));
        auto position = body->GetPosition();
        position.y += mHeight;
        SetPosition(position);
        if (mEnabled && mShowHp && mRead)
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
            if (mEnabled && mShowHp)
            {
                GetComponent<TextBillboardComponent>()->SetText(ActorHud::NameText(mName, hp));
            }
            mHp = hp;
            mInitialized = true;
        }
    }

    TargetHandle mTarget;
    ActorHandle mOwner;
    std::string mName;
    float mHeight{};
    std::string mStyleId, mDefinition;
    bool mEnabled{};
    bool mShowHp{};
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
    // 値更新と可視性判定で同じ読取結果を使い、対象が失効したら前回の HP を隠す。
    const auto available = std::make_shared<bool>(false);
    const auto registration = mBindings.BindGauge(slot,
        [this, available, read = std::move(read), caption = std::move(caption)](HudGauge& gauge, const Vector3&)
        {
            *available = ApplyHealth(gauge, read(), caption);
        },
        [this, id, available, visible = std::move(visible)]
        {
            return *available && IsVisible(id) && (!visible || visible());
        });
    mSlots.emplace(std::move(slot), Slot{id, registration});
    mVisibility.emplace(id, true);
    return id;
}

ActorHud::Id ActorHud::Track(Prefab& body, const NameBoardDesc& anchor, Reader read, std::string styleId)
{
    auto* owner = body.GetActorHandle().Resolve();
    if (!owner || body.IsDespawned() || anchor.name.empty())
    {
        return {};
    }
    auto* app = owner->GetApp();
    // 本体のスケールから独立したワールド座標で描画する。
    auto* actor = app->GetActorManager()->Create<NameBoardActor>(body, anchor, std::move(styleId));
    const auto id = ++mNext;
    mBoards.emplace(id, actor->GetHandle());
    mVisibility.emplace(id, true);
    auto* board = actor->CreateComponent<TextBillboardComponent>(101);
    board->SetScale(0.01f);
    actor->Observe(body, std::move(read));
    actor->Apply(mStyles, Distance(), IsVisible(id));
    return id;
}

void ActorHud::SetNameBoards(const HudNameBoards& boards, const std::string& scene)
{
    boards.Validate();
    mStyles = boards;
    mDistance = boards.Distance(scene);
    for (const auto& [id, handle] : mBoards)
    {
        if (auto* actor = static_cast<NameBoardActor*>(handle.Resolve()))
        {
            actor->Apply(mStyles, Distance(), IsVisible(id));
        }
    }
}

void ActorHud::ShowNameBoardsWhen(HudBindings::Visible condition)
{
    mNameBoardCondition = std::move(condition);
    Update();
}

void ActorHud::SetNameBoardsVisible(bool visible)
{
    if (mNameBoardsVisible != visible)
    {
        mNameBoardsVisible = visible;
        Update();
    }
}

void ActorHud::Detach(Marker& marker)
{
    if (auto* owner = marker.owner.Resolve())
    {
        owner->RemoveComponent(marker.candidate);
        owner->RemoveComponent(marker.locked);
    }
}

void ActorHud::ClearMarkers()
{
    for (auto& [id, marker] : mMarkers)
    {
        Detach(marker);
    }
    mMarkers.clear();
}

void ActorHud::SetLockOnObserver(Character* observer)
{
    mSelection.reset();
    ClearMarkers();
    mObserver = observer ? observer->GetTargetHandle() : TargetHandle{};
    auto* lock = observer ? observer->GetLockOnController() : nullptr;
    if (lock)
    {
        mSelection = lock->SubscribeSelectionChanged([this](const LockOnController& selection)
        {
            SyncMarkers(selection);
        });
        SyncMarkers(*lock);
    }
}

std::shared_ptr<Texture> ActorHud::LoadMarkerTexture(AssetManager& assets, const std::string& image)
{
    if (image.empty())
    {
        return {};
    }
    const auto [mount, path] = assets.SplitPath(image);
    auto texture = assets.GetTexture(mount, path);
    if (!texture)
    {
        throw std::runtime_error("Cannot load lock-on marker: " + image);
    }
    return texture;
}

void ActorHud::ConfigureMarker(GroundConformSpriteComponent& sprite, const HudLockOnMarkers& style)
{
    sprite.SetSize(style.size.x, style.size.y);
    sprite.SetBlendAdd(false);
    sprite.SetAlpha(1.f);
    sprite.SetGroundLift(style.groundLift);
    sprite.SetFitToGroundPlane(style.fitToGroundPlane);
}

void ActorHud::SetLockOnMarkers(const HudLockOnMarkers& markers, AssetManager& assets)
{
    markers.Validate();
    auto candidate = LoadMarkerTexture(assets, markers.candidate);
    auto locked = LoadMarkerTexture(assets, markers.locked);
    // 同じパスでも素材の再読込で画像が入れ替わる場合がある。
    if (markers == mMarkerStyle && candidate == mCandidateTexture && locked == mLockedTexture)
    {
        return;
    }
    ClearMarkers();
    mMarkerStyle = markers;
    mCandidateTexture = std::move(candidate);
    mLockedTexture = std::move(locked);
    RefreshMarkers();
}

void ActorHud::SetLockOnMarkersVisible(bool visible)
{
    mMarkersVisible = visible;
    RefreshMarkers();
}

void ActorHud::RefreshMarkers()
{
    auto* observer = dynamic_cast<Character*>(mObserver.Resolve());
    if (auto* lock = observer ? observer->GetLockOnController() : nullptr)
    {
        SyncMarkers(*lock);
    }
    else
    {
        ClearMarkers();
    }
}

void ActorHud::SyncMarkers(const LockOnController& selection)
{
    auto* observer = mObserver.Resolve();
    if (!observer || !observer->IsActive() || !mVisible ||
        !mMarkersVisible || !mMarkerStyle.enabled || (!mCandidateTexture && !mLockedTexture))
    {
        ClearMarkers();
        return;
    }
    selection.VisitCandidates([this](Prefab& target, bool locked)
    {
        auto* body = dynamic_cast<Character*>(&target);
        auto* owner = target.GetActorHandle().Resolve();
        static const std::string kNoDefinition;
        if (!owner || !mMarkerStyle.Includes(body ? body->DefinitionId() : kNoDefinition))
        {
            return;
        }
        const auto id = target.GetTargetHandle().InstanceId();
        auto [it, added] = mMarkers.try_emplace(id);
        auto& marker = it->second;
        if (added)
        {
            // 本体の GravityComponent を使って斜面や水面に追従する。
            auto attach = [&](const std::shared_ptr<Texture>& texture) -> GroundConformSpriteComponent*
            {
                if (!texture)
                {
                    return nullptr;
                }
                auto* sprite = owner->CreateComponent<GroundConformSpriteComponent>();
                sprite->SetTexture(texture);
                ConfigureMarker(*sprite, mMarkerStyle);
                return sprite;
            };
            marker.owner = target.GetActorHandle();
            marker.candidate = attach(mCandidateTexture);
            marker.locked = attach(mLockedTexture);
            const auto remove = [this, id]
            {
                if (auto node = mMarkers.extract(id))
                {
                    Detach(node.mapped());
                }
            };
            marker.deactivated = target.OnDeactivated().Subscribe([remove](const LifecycleEvent&)
            {
                remove();
            });
            if (body)
            {
                marker.status = body->OnStatusChanged().Subscribe([remove](const auto& status)
                {
                    if (status && status->defeated)
                    {
                        remove();
                    }
                });
            }
        }
        marker.retained = true;
        if (marker.candidate)
        {
            marker.candidate->SetVisible(!locked);
        }
        if (marker.locked)
        {
            marker.locked->SetVisible(locked);
        }
    });
    std::erase_if(mMarkers, [](auto& entry)
    {
        auto& marker = entry.second;
        if (std::exchange(marker.retained, false))
        {
            return false;
        }
        Detach(marker);
        return true;
    });
}

void ActorHud::Collect()
{
    SyncNameBoards(false);
}

void ActorHud::SetAllVisible(bool visible)
{
    mVisible = visible;
    RefreshMarkers();
    Update();
}

void ActorHud::Update()
{
    SyncNameBoards(true);
}

void ActorHud::SyncNameBoards(bool force)
{
    // 通常フレームは失効した登録だけを回収し、表示条件が変わったときに全名札を同期する。
    const bool allowed = !mNameBoardCondition || mNameBoardCondition();
    const bool sync = force || allowed != mNameBoardConditionMet;
    mNameBoardConditionMet = allowed;
    for (auto it = mBoards.begin(); it != mBoards.end();)
    {
        const auto& [id, entry] = *it++;
        auto* actor = static_cast<NameBoardActor*>(entry.Resolve());
        if (!actor || (sync && !actor->Sync(IsVisible(id))))
        {
            Remove(id);
        }
    }
}

bool ActorHud::IsVisible(Id id) const
{
    const auto it = mVisibility.find(id);
    return mVisible && it != mVisibility.end() && it->second &&
           (!mBoards.contains(id) || (mNameBoardsVisible && mNameBoardConditionMet && mStyles.enabled));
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
                actor->Sync(IsVisible(id));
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
    SetLockOnObserver(nullptr);
    mMarkerStyle = {};
    mCandidateTexture.reset();
    mLockedTexture.reset();
    mMarkersVisible = true;
    while (!mVisibility.empty())
    {
        Remove(mVisibility.begin()->first);
    }
    mStyles = {};
    mDistance = {};
    mNameBoardsVisible = true;
    mNameBoardCondition = {};
    mNameBoardConditionMet = true;
    mVisible = true;
}

} // namespace toy::kit
