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

    Id Track(Character& body, const CharacterCreateInfo& style);
    Id BindHealth(std::string slot, Reader read, HudBindings::Visible visible, Caption caption = {});
    void Remove(Id id);
    void Clear();
    void SetVisible(Id id, bool visible);
    void SetAllVisible(bool visible) { mVisible = visible; }
    bool IsVisible(Id id) const;
    void Update();

    static bool ApplyHealth(HudGauge& gauge, const std::optional<CharacterStatus>& status,
                            const Caption& caption = {});
    static std::string NameText(const std::string& name, const std::optional<CharacterStatus>& status);

private:
    struct Board
    {
        TargetHandle target;
        ActorHandle owner;
        ActorHandle actor;
        std::string name;
        float height{};
        bool showHp{};
    };
    HudBindings& mBindings;
    Id mNext{};
    bool mVisible{true};
    std::map<Id, bool> mVisibility;
    std::map<Id, Board> mBoards;
    std::map<std::string, Id> mSlots;
};

} // namespace toy::kit
