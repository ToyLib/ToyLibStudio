#pragma once

#include "Camera/CameraManager.h"
#include "KitWorld/Prefab/TargetHandle.h"
#include "KitScenario/ScenarioPlayer.h"
#include "UI/UIScreen.h"
#include "Utils/Tween.h"
#include <functional>

namespace toy::kit {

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
