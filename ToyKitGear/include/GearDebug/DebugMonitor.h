#pragma once
#include "Engine/Core/Actor.h"

#include "Engine/Developer/DebugStats.h"
#include "Asset/AssetManager.h"
#include <optional>
#include <memory>
#include "Render/GpuProfile.h"
#include "GearUI/ImGuiSystem.h"
#include "Utils/MathUtil.h"
#include <array>
#include <string>

namespace toy { class Application; }

namespace toy::kit::gear {

//=============================================================================
// DebugMonitor
//  開発者モードで ImGuiSystem が所有する監視パネル。
//  Actor として登録しないため、計測対象の個体数や更新順に影響しない。
//=============================================================================
class DebugMonitor final : public ImGuiSystem::Monitor
{
public:
    static void Attach(Application& app);
    static DebugMonitor* Get(const Application& app);
    explicit DebugMonitor(Application& app);
    ~DebugMonitor() override;
    DebugMonitor(const DebugMonitor&) = delete;
    DebugMonitor& operator=(const DebugMonitor&) = delete;

    void Update() override;
    void ProcessInput(const struct InputState& state) override;

    // F3 と F4 は独立した表示先で、同じフレーム統計を使う。
    void SetEnabled(bool enabled);
    void SetDetailsEnabled(bool enabled) override;
    bool IsDetailsEnabled() const override { return mDetailsEnabled; }
    bool IsProfilerVisible() const { return mProfilerVisible; }
    bool IsEnabled() const { return bool(mPanel); }

    void SetCollidersVisible(bool visible);
    bool AreCollidersVisible() const;
    bool AreDebugLinesVisible() const;

    void SetTextColor(const Vector3& color) { mTextColor = color; }

private:
    using DrawTab = void (DebugMonitor::*)();
    DrawTab mSelectedTab = &DebugMonitor::DrawMainTab;

    bool mDetailsEnabled{};
    bool mProfilerVisible{};
    void DrawPerformance();
    void DrawPanel(bool external) override;
    void DrawMainTab();
    void DrawProfiler();
    void DrawGpuProfile();
    void DrawAssetsTab();
    void DrawAudioTab();
    void DrawInputTab();
    void DrawActorsTab();
    void DrawPhysicsTab();
    void DrawUITab();
    void DrawCameraTab();
    void DrawAnimationTab();
    void DrawParticleTab();
    void DrawEnvironmentTab();
    int mParticleIndex = 0;
    struct PreviewData;
    std::unique_ptr<PreviewData> mPreview;
    ActorHandle mAnimationActor;
    int mAnimationMesh = 0;
    char mPhysicsSearch[96]{};
    int mPhysicsFilter{};
    char mActorSearch[96]{};
    int mActorFilter{};
    void SampleStats();
    void DrawFPSHistory(const Vector3& color) const;
    void DrawRendererSettings();

    Application& mApp;
    DebugStats mSnapshot;
    GpuProfile mGpuSnapshot;
    std::optional<AssetStats> mAssetSnapshot;
    static constexpr int HistorySize { 180 };
    std::array<float, HistorySize> mFPSHistory{};
    int mNextSample    { 0 };
    int mSampleCount   { 0 };
    float mSmoothedFPS { 0.0f };
    Vector3 mTextColor { 0.4f, 0.86f, 0.8f };

    float mRefreshAccum { 0.0f };
    static constexpr float mRefreshInterval { 0.25f };
    std::string mBackendName;
    std::string mDeviceName;
    ImGuiSystem::PanelHandle mPanel;
    Vector2 mPerformancePosition { 12.f, 10.f };
    Vector2 mPanelPosition { 248.f, 10.f };
};

} // namespace toy::kit::gear
