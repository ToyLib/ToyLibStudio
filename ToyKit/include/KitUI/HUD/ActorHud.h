#pragma once

#include "KitCharacter/CharacterCreateInfo.h"
#include "KitPrefab/TargetHandle.h"
#include "KitUI/HUD/HudBindings.h"

namespace toy::kit {

class ActorHud
{
public:
    using Id = uint64_t;
    using Reader = std::function<std::optional<CharacterStatus>()>;
    using Caption = std::function<std::string(const CharacterStatus&)>;

    // bindings はこの管理器より長く保持する。
    explicit ActorHud(HudBindings& bindings) : mBindings(bindings) {}
    ~ActorHud();
    ActorHud(const ActorHud&) = delete;
    ActorHud& operator=(const ActorHud&) = delete;

    // 対象が退場済み、または名前が空なら 0 を返す。
    Id Track(Prefab& body, const NameBoardDesc& anchor, Reader read = {}, std::string styleId = {});
    void SetNameBoards(const HudNameBoards& boards, const std::string& scene);
    void OverrideDistance(std::optional<NameBoardDistance> distance);
    NameBoardDistance Distance() const { return mOverride.value_or(mDistance); }
    Id BindHealth(std::string slot, Reader read, HudBindings::Visible visible, Caption caption = {});
    void Remove(Id id);
    void Clear();
    void SetVisible(Id id, bool visible);
    void SetAllVisible(bool visible);
    bool IsVisible(Id id) const;
    void Update();
    void Collect();

    static std::string HealthText(const std::string& name, const CharacterStatus& hp);
    bool ApplyHealth(HudGauge& gauge, const std::optional<CharacterStatus>& status,
                     const Caption& caption = {}) const;
    static std::string NameText(const std::string& name, const std::optional<CharacterStatus>& status);

private:
    HudBindings& mBindings;
    HudNameBoards mStyles;
    NameBoardDistance mDistance;
    std::optional<NameBoardDistance> mOverride;
    Id mNext{};
    bool mVisible{true};
    std::map<Id, bool> mVisibility;
    std::map<Id, ActorHandle> mBoards;
    struct Slot
    {
        Id id{};
        HudBindings::GaugeId registration{};
    };
    std::map<std::string, Slot> mSlots;
};

} // namespace toy::kit
