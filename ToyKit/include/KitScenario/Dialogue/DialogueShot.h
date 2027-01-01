#pragma once

#include "Camera/CameraManager.h"
#include "KitWorld/Prefab/TargetHandle.h"
#include "KitScenario/ScenarioPlayer.h"
#include "UI/UIScreen.h"
#include "Utils/Tween.h"
#include <functional>

namespace toy::kit {

// 二人の中点を基準にした会話用の構図。距離と高さはワールド単位。
struct DialogueShotDesc
{
    float sideDistance{4.5f};
    float towardFirst{2.2f};
    float eyeHeight{2.1f};
    float targetHeight{1.25f};
    float duration{.6f}; // 寄りと復帰の秒数。振り向きは寄りの前半で完了する。
};

// 会話 UI の下に積み、復帰完了まで通常の追従カメラと入力を停止する。
class DialogueShot final : public UIScreen
{
public:
    explicit DialogueShot(Application* app);
    ~DialogueShot() override;

    // 会話 UI を開く前に呼ぶ。一時視点が使用中なら何も変更しない。
    bool Begin(Prefab& first, Prefab& second, const DialogueShotDesc& desc = {});
    ScenarioPlayer::OnCamera CameraHandler(const class IScene& scene, std::map<std::string, TargetHandle> cast);
    bool IsPlaying() const { return mViewID != 0; }
    void Return(std::function<void()> done = {});
    void Cancel(); // 完了通知を破棄し、元の向きとビューを即時復元する。
    void OnUpdate(float dt) override;

private:
    friend class DialogueController;
    bool BeginSolo(Prefab& actor, const Vector3& eye, const Vector3& target);
    struct Turn
    {
        TargetHandle actor;
        Quaternion from, to;
        void Apply(float weight) const;
    };
    void FaceEachOther(float weight);
    void Finish(bool completed);

    Turn mFirst, mSecond;
    struct Focus
    {
        TargetHandle actor;
        Vector3 eye, offset, target;
        std::string marker;
    };
    std::optional<Focus> mFocus;
    float mDuration{};
    Tween mFacing{0.f};
    CameraManager::ViewID mViewID{};
    std::function<void()> mDone;
};

} // namespace toy::kit
