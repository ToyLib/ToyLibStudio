#pragma once

#include "KitWorld/Prefab/TargetHandle.h"
#include "KitEvent/Signal.h"
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace toy { class ColliderComponent; }

namespace toy::kit {
struct CharacterCreateInfo;

//=============================================================================
// LockOnController
//  観測者のセンサーから候補を集め、候補と確定対象の状態を通知する。
//  観測者と同じ寿命で使い、画面上の X 座標への投影は描画側に委ねる。
//=============================================================================
class LockOnController
{
public:
    // 投影結果が nullopt の個体は候補から除く。
    using ProjectX = std::function<std::optional<float>(const toy::ColliderComponent&)>;
    enum class Mode { Free, Locked, Retargeting };
    enum class Direction { Left, Right };

    LockOnController(Prefab& observer, const CharacterCreateInfo& desc, ProjectX project);
    ~LockOnController();
    LockOnController(const LockOnController&) = delete;
    LockOnController& operator=(const LockOnController&) = delete;
    Mode GetMode() const { return mMode; }
    const toy::ColliderComponent* LockedCollider() const;

    // 見失い猶予中の確定対象は候補に含まれない。
    void VisitCandidates(const std::function<void(Prefab&, bool)>& visit) const;
    // 候補更新や操作が確定した時点で通知する。候補が同じ更新も含む。
    [[nodiscard]] std::shared_ptr<void> SubscribeSelectionChanged(Signal<LockOnController>::Handler handler) const
    {
        return mSelectionChanged.Subscribe(std::move(handler));
    }

    // すでにロック中なら現在の対象の有効性を返す。攻撃中や再選択中は新しいロックを開始しない。
    bool TryLock(bool attacking);
    void Select(Direction direction, bool attacking);
    void Release(); // ロックを解除し、候補は残す
    void Reset();   // 観測終了時に候補も消す
    void ValidateTarget(); // ヒットストップ中も実行する
    void Update(float dt, bool attacking, bool movable);

private:
    struct Candidate
    {
        TargetHandle target;
        float screenX;
        float distanceSq;
    };
    void ClearLock(Mode next);
    bool CheckObserver();
    bool DropInvalidTarget();
    void UpdateRange(float dt, bool attacking, bool movable);
    void Refresh(bool limitRange);
    bool Contains(const Prefab* target) const;
    void ChooseInitial();
    void Lock(TargetHandle target);
    static const toy::ColliderComponent* Body(Prefab* target);

    Prefab& mObserver;
    ProjectX mProject;
    float mBreakSq;
    float mGrace;
    bool mNearest;
    bool mAutoRetarget;
    std::vector<Candidate> mCandidates;
    TargetHandle mTarget;
    Mode mMode{Mode::Free};
    float mLostTime{};
    mutable Signal<LockOnController> mSelectionChanged;
};

} // namespace toy::kit
