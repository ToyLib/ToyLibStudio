#pragma once

#include "KitCharacter/CharacterCreateInfo.h"
#include "KitWorld/Prefab/TargetHandle.h"
#include "KitUI/HUD/HudBindings.h"

namespace toy { class AssetManager; class GroundConformSpriteComponent; class Texture; }

namespace toy::kit {

class LockOnController;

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
    // 演出中の名札だけを制御する。HUD 定義や個別の表示指定は変更しない。
    void SetNameBoardsVisible(bool visible);
    // 個別の表示設定と併用し、初回・通常更新・ポーズ中に再評価する。
    void ShowNameBoardsWhen(HudBindings::Visible condition);
    // Designer の単体プレビューでも実行時と同じ画像解決と接地設定を使う。
    static std::shared_ptr<Texture> LoadMarkerTexture(AssetManager& assets, const std::string& image);
    static void ConfigureMarker(GroundConformSpriteComponent& sprite, const HudLockOnMarkers& style);

    void SetLockOnObserver(Character* observer);
    void SetLockOnMarkers(const HudLockOnMarkers& markers, AssetManager& assets);
    void SetLockOnMarkersVisible(bool visible);
    NameBoardDistance Distance() const { return mDistance; }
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
    struct Marker
    {
        ActorHandle owner;
        GroundConformSpriteComponent* candidate{};
        GroundConformSpriteComponent* locked{};
        std::shared_ptr<void> deactivated;
        std::shared_ptr<void> status;
        bool retained{};
    };
    void SyncNameBoards(bool force);
    void SyncMarkers(const LockOnController& selection);
    void RefreshMarkers();
    void ClearMarkers();
    static void Detach(Marker& marker);
    TargetHandle mObserver;
    std::shared_ptr<void> mSelection;
    HudLockOnMarkers mMarkerStyle;
    std::shared_ptr<Texture> mCandidateTexture, mLockedTexture;
    bool mMarkersVisible{true};
    std::map<uint64_t, Marker> mMarkers;

    HudBindings& mBindings;
    HudNameBoards mStyles;
    NameBoardDistance mDistance;
    bool mNameBoardsVisible{true};
    HudBindings::Visible mNameBoardCondition;
    bool mNameBoardConditionMet{true};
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
