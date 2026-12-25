#include "GearUI/Theme.h"
#include "GearDebug/DebugMonitor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "Input/ToolShortcuts.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {


void DebugMonitor::Attach(Application& app)
{
    ImGuiSystem::Attach(app).RegisterMonitor([](Application& owner) -> std::unique_ptr<ImGuiSystem::Monitor> {
        return std::make_unique<DebugMonitor>(owner);
    });
}

DebugMonitor* DebugMonitor::Get(const Application& app)
{
    auto* ui = ImGuiSystem::Get(app);
    return ui ? dynamic_cast<DebugMonitor*>(ui->GetMonitor()) : nullptr;
}

void DebugMonitor::SetEnabled(bool enabled)
{
    if (enabled == IsEnabled())
    {
        return;
    }
    if (enabled)
    {
        auto* gui = ImGuiSystem::Get(mApp);
        if (!gui)
        {
            return;
        }
        mPanel = gui->RegisterPanel([this] { DrawPerformance(); });
        mNextSample = mSampleCount = 0;
        mSmoothedFPS = mApp.GetCompletedFrameStats().FPS;
        SampleStats();
    }
    else
    {
        mPanel.reset();
        mProfilerVisible = false;
        if (auto* renderer = mApp.GetRenderer())
        {
            renderer->SetGpuProfileMode(GpuProfileMode::Off);
        }
    }
}

void DebugMonitor::SetDetailsEnabled(bool enabled)
{
    if (enabled == mDetailsEnabled)
    {
        return;
    }
    mDetailsEnabled = enabled;
    if (enabled && !IsEnabled())
    {
        SampleStats();
    }
}

void DebugMonitor::SetCollidersVisible(bool visible)
{
    mApp.SetCollidersVisible(visible);
}

bool DebugMonitor::AreCollidersVisible() const
{
    return mApp.AreCollidersVisible();
}

bool DebugMonitor::AreDebugLinesVisible() const
{
    return mApp.AreDebugLinesVisible();
}

void DebugMonitor::SampleStats()
{
    mRefreshAccum = 0.0f;
    mSnapshot = mApp.GetCompletedFrameStats();
    mAssetSnapshot.reset();
    if (IsEnabled())
    {
        mGpuSnapshot = mApp.GetRenderer()->GetGpuProfile();
    }
    mSnapshot.FPS = mSmoothedFPS;
}

void DebugMonitor::Update()
{
    if (!IsEnabled() && !mDetailsEnabled)
    {
        return;
    }
    const auto& stats = mApp.GetCompletedFrameStats();
    const float fps = stats.FPS;
    if (fps <= 0.0f)
    {
        return;
    }

    // 瞬間的な落ち込みを残すためグラフは実測値、見出しは平滑化した値を使う。
    if (IsEnabled())
    {
        mFPSHistory[mNextSample] = fps;
        mNextSample = (mNextSample + 1) % HistorySize;
        mSampleCount = std::min(mSampleCount + 1, HistorySize);
        mSmoothedFPS = mSmoothedFPS == 0.0f ? fps : mSmoothedFPS * 0.8f + fps * 0.2f;
    }

    mRefreshAccum += stats.DeltaTimeMs * 0.001f;
    if (mRefreshAccum >= RefreshInterval || mSnapshot.DeltaTimeMs <= 0.f)
    {
        SampleStats();
    }
}

void DebugMonitor::DrawFPSHistory() const
{
    if (mSampleCount < 2)
    {
        return;
    }
    const auto [low, high] = std::minmax_element(mFPSHistory.begin(), mFPSHistory.begin() + mSampleCount);
    const float top = std::max(60.0f, std::ceil(*high / 30.0f) * 30.0f);
    // 一周後は次の書き込み先が最古のサンプル。右端を常に最新にする。
    const int oldest = mSampleCount == HistorySize ? mNextSample : 0;
    ImGui::PushStyleColor(ImGuiCol_PlotLines, toy::kit::gear::theme::Accent());
    ImGui::PlotLines("##fps", mFPSHistory.data(), mSampleCount, oldest, nullptr,
                     0.0f, top, {-1, 60});
    ImGui::PopStyleColor();
    ImGui::TextDisabled(Tr("%d frames   %.1f - %.1f FPS"), mSampleCount, *low, *high);
}

void DebugMonitor::DrawRendererSettings()
{
    // キー操作やシーン遷移で変更された設定も反映するため、値は毎フレーム取得する。
    auto* renderer = mApp.GetRenderer();
    bool vsync = renderer->IsVSyncEnabled();
    bool colliders = AreCollidersVisible();
    bool shadows = renderer->IsShadowEnabled();
    const auto title = [](const auto& binding) {
        return std::string(Tr(binding.label)) + " (" + binding.name + ")###" + binding.label;
    };
    const float column = ImGui::GetFontSize() * 10;
    if (ImGui::Checkbox(title(shortcut::VSync).c_str(), &vsync))
    {
        renderer->SetVSync(vsync);
    }
    ImGui::SameLine(column);
    if (ImGui::Checkbox(title(shortcut::Colliders).c_str(), &colliders))
    {
        SetCollidersVisible(colliders);
    }
    bool lines = AreDebugLinesVisible();
    if (ImGui::Checkbox(title(shortcut::Lines).c_str(), &lines))
    {
        mApp.SetDebugLinesVisible(lines);
    }
    ImGui::SameLine(column);
    if (ImGui::Checkbox(title(shortcut::Shadows).c_str(), &shadows))
    {
        renderer->SetShadowEnabled(shadows);
    }
}

void DebugMonitor::DrawGpuProfile()
{
    auto& renderer = *mApp.GetRenderer();
    auto& snapshot = mGpuSnapshot;
    const auto& profile = renderer.GetGpuProfile();
    if (profile.capability == GpuProfileMode::Off)
    {
        ImGui::TextDisabled("%s", Tr("GPU timing unavailable"));
        return;
    }
    bool enabled = profile.mode != GpuProfileMode::Off;
    if (ImGui::Checkbox(Label("GPU profiling"), &enabled))
    {
        renderer.SetGpuProfileMode(enabled ? profile.capability : GpuProfileMode::Off);
    }
    if (!enabled)
    {
        return;
    }

    if (profile.capability == GpuProfileMode::Passes)
    {
        ImGui::SameLine();
        bool details = profile.mode == GpuProfileMode::Passes;
        if (ImGui::Checkbox(Label("Details"), &details))
        {
            renderer.SetGpuProfileMode(details ? GpuProfileMode::Passes : GpuProfileMode::Frame);
        }
    }
    else
    {
        ImGui::TextDisabled("%s", Tr("Frame timer only"));
    }

    // 最初の計測結果はすぐに表示し、以降は CPU 統計と同じ間隔で更新する。
    if (profile.session != snapshot.session || !snapshot.latest.frame)
    {
        snapshot = profile;
    }
    const auto& result = snapshot.latest;
    if (profile.missed)
    {
        ImGui::TextDisabled(Tr("Missed %llu"), static_cast<unsigned long long>(profile.missed));
    }
    if (!result.frame)
    {
        ImGui::TextDisabled("%s", Tr("Waiting for GPU results"));
        return;
    }
    auto duration = [](double ms) {
        ImGui::SameLine(ImGui::GetFontSize() * 10.5f);
        if (ms == 0)
        {
            ImGui::TextDisabled("%s", Tr("  unresolved"));
        }
        else if (ms < 0.001)
        {
            ImGui::TextDisabled("  < 0.001 ms");
        }
        else
        {
            ImGui::Text("%9.3f ms", ms);
        }
    };
    ImGui::TextUnformatted(Tr("GPU Frame"));
    duration(result.ms);
    ImGui::TextDisabled(Tr("Frame %llu   Delay %llu"),
        static_cast<unsigned long long>(result.frame),
        static_cast<unsigned long long>(snapshot.frame - result.frame));
    if (result.count && ImGui::TreeNodeEx(Label("GPU passes"), ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (profile.groupColorScopes)
        {
            ImGui::TextDisabled("%s", Tr("Grouped by render target"));
        }
        if (profile.graphicsPassesOnly)
        {
            ImGui::TextDisabled("%s", Tr("Upload and Compute included in GPU Frame only"));
        }
        for (unsigned i = 0; i < result.count; ++i)
        {
            const auto& pass = result.passes[i];
            if (pass.index < 0)
            {
                ImGui::TextUnformatted(pass.name);
            }
            else
            {
                ImGui::Text("%s[%d]", pass.name, pass.index);
            }
            duration(pass.ms);
        }
        if (result.omitted)
        {
            ImGui::TextDisabled(Tr("%u omitted"), result.omitted);
        }
        ImGui::TreePop();
    }
}

void DebugMonitor::DrawPerformance()
{
    const auto size = ImGui::GetIO().DisplaySize;
    const float width = std::min(mProfilerVisible ? 380.f : 240.f, std::max(1.f, size.x - 12));
    ImGui::SetNextWindowPos({std::clamp(mPerformancePosition.x, 0.f, std::max(0.f, size.x - width)),
                             std::clamp(mPerformancePosition.y, 0.f, std::max(0.f, size.y - 40.f))},
                            ImGuiCond_Appearing);
    ImGui::SetNextWindowSize({width, 0});
    const float height = std::max(40.f, size.y - mPerformancePosition.y - 8.f);
    ImGui::SetNextWindowSizeConstraints({width, 0}, {width, height});
    ImGui::SetNextWindowBgAlpha(0.76f);
    constexpr auto flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_AlwaysAutoResize |
                           ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
    if (ImGui::Begin(mProfilerVisible ? "###Profiler" : "###PerformanceMonitor", nullptr, flags))
    {
        ImGui::TextColored(toy::kit::gear::theme::Accent(), "%.1f FPS", mSnapshot.FPS);
        ImGui::SameLine();
        ImGui::TextDisabled("F3  %s", mProfilerVisible ? Tr("Profiler") : Tr("Compact"));
        if (mProfilerVisible)
        {
            DrawProfiler();
        }
        else
        {
            if (mSampleCount > 1)
            {
                ImGui::PlotLines("##FPS", mFPSHistory.data(), mSampleCount,
                                 mSampleCount == HistorySize ? mNextSample : 0, nullptr, 0.f, FLT_MAX, {-1, 32});
            }
            const auto timing = [](const char* label, float ms) {
                ImGui::TextUnformatted(label);
                ImGui::SameLine(ImGui::GetFontSize() * 6.5f);
                ImGui::Text("%7.2f ms", ms);
            };
            timing(Tr("Frame"), mSnapshot.DeltaTimeMs);
            timing(Tr("Update"), mSnapshot.UpdateTotalTimeMs);
            timing(Tr("Render"), mSnapshot.RenderTimeMs);
            const auto& gpu = mApp.GetRenderer()->GetGpuProfile();
            if (gpu.mode != GpuProfileMode::Off && gpu.session == mGpuSnapshot.session && mGpuSnapshot.latest.frame)
            {
                timing("GPU", mGpuSnapshot.latest.ms);
            }
            ImGui::Text("%s", Tr("Draw calls"));
            ImGui::SameLine(ImGui::GetFontSize() * 6.5f);
            ImGui::Text("%7d", mSnapshot.DrawCallCount);
        }
    }
    const auto pos = ImGui::GetWindowPos();
    mPerformancePosition = Vector2(pos.x, pos.y);
    ImGui::End();
}

void DebugMonitor::DrawPanel(bool external)
{
    const auto size = ImGui::GetIO().DisplaySize;
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
    if (external)
    {
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize(size);
        flags |= ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize;
    }
    else
    {
        const float width = std::min(360.f, std::max(1.f, size.x - 24));
        ImGui::SetNextWindowPos({std::clamp(mPanelPosition.x, 0.f, std::max(0.f, size.x - width)),
                                 std::clamp(mPanelPosition.y, 0.f, std::max(0.f, size.y - 36.f))},
                                ImGuiCond_Appearing);
        ImGui::SetNextWindowSizeConstraints({width, 0}, {width, std::max(1.f, size.y - 20)});
        ImGui::SetNextWindowBgAlpha(0.90f);
        flags |= ImGuiWindowFlags_AlwaysAutoResize;
    }
    const auto& stats = mSnapshot;
    char title[96];
    std::snprintf(title, sizeof(title), "%s  %s###ToyLibDebugMonitor", shortcut::Monitor.name, Tr("Debug Monitor"));
    if (ImGui::Begin(title, nullptr, flags))
    {
        ImGui::TextWrapped("%s", mDeviceName.c_str());
        ImGui::TextDisabled("%s   %d x %d", mBackendName.c_str(), stats.ScreenW, stats.ScreenH);

        if (ImGui::BeginTabBar("MonitorTabs", ImGuiTabBarFlags_FittingPolicyScroll))
        {
            // F4 を閉じると ImGui のコンテキストが作り直されることがある。
            // 再表示したフレームだけ前回の選択を復元し、以後はタブ操作に任せる。
            const bool restore = ImGui::IsWindowAppearing();
            // 選択した描画関数を覚えておき、タブバーの外で選択中の内容だけを描く。
            struct Tab { const char* label; DrawTab draw; };
            static constexpr Tab tabs[] = {
                {"Main", &DebugMonitor::DrawMainTab},
                {"Assets", &DebugMonitor::DrawAssetsTab},
                {"Audio", &DebugMonitor::DrawAudioTab},
                {"Input", &DebugMonitor::DrawInputTab},
                {"Actors", &DebugMonitor::DrawActorsTab},
                {"Physics", &DebugMonitor::DrawPhysicsTab},
                {"UI", &DebugMonitor::DrawUITab},
                {"Camera", &DebugMonitor::DrawCameraTab},
                {"Animation", &DebugMonitor::DrawAnimationTab},
                {"Particle", &DebugMonitor::DrawParticleTab},
                {"Environment", &DebugMonitor::DrawEnvironmentTab},
            };
            for (const auto& tab : tabs)
            {
                const auto tabFlags = restore && mSelectedTab == tab.draw ? ImGuiTabItemFlags_SetSelected : 0;
                if (!ImGui::BeginTabItem(Label(tab.label), nullptr, tabFlags))
                {
                    continue;
                }
                // SetSelected は次のフレームで反映される。復元中は先頭タブで上書きしない。
                if (!restore)
                {
                    mSelectedTab = tab.draw;
                }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
            (this->*mSelectedTab)();
        }
    }
    const auto pos = ImGui::GetWindowPos();
    if (!external)
    {
        mPanelPosition = Vector2(pos.x, pos.y);
    }
    ImGui::End();
}

void DebugMonitor::ProcessInput(const InputState& state)
{
    if (state.Keyboard.Pressed(shortcut::Performance.key))
    {
        if (!IsEnabled())
        {
            SetEnabled(true);
        }
        else if (!mProfilerVisible)
        {
            mProfilerVisible = true;
        }
        else
        {
            SetEnabled(false);
        }
    }

    if (state.Keyboard.Pressed(shortcut::Monitor.key))
    {
        SetDetailsEnabled(!IsDetailsEnabled());
    }

    if (state.Keyboard.Pressed(shortcut::Colliders.key))
    {
        SetCollidersVisible(!AreCollidersVisible());
    }

    if (state.Keyboard.Pressed(shortcut::Lines.key))
    {
        mApp.SetDebugLinesVisible(!AreDebugLinesVisible());
    }

    if (state.Keyboard.Pressed(shortcut::Shadows.key))
    {
        if (auto* renderer = mApp.GetRenderer())
        {
            renderer->SetShadowEnabled(!renderer->IsShadowEnabled());
        }
    }

    if (state.Keyboard.Pressed(shortcut::VSync.key))
    {
        auto* renderer = mApp.GetRenderer();
        if (renderer)
        {
            renderer->SetVSync(!renderer->IsVSyncEnabled());
        }
    }
}

} // namespace toy::kit::gear
