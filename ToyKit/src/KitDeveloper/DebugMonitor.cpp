#include "Graphics/Effect/ParticleComponent.h"
#include "KitParticle/ParticleDefinition.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "Asset/Geometry/Mesh.h"
#include "Engine/Core/ActorManager.h"
#include "CameraDiagram.h"
#include "Camera/CameraManager.h"
#include "Camera/FixedCameraComponent.h"
#include "Camera/FollowCameraComponent.h"
#include "Camera/OrbitCameraComponent.h"
#include "KitDeveloper/DebugMonitor.h"
#include "KitScene/SceneEnvironment.h"
#include "Environment/EnvironmentSystem.h"
#include "Engine/Core/Application.h"
#include "Physics/PhysWorld.h"
#include "UI/UIStack.h"
#include "Audio/AudioSystem.h"
#include "Input/InputSystem.h"
#include "Render/RenderBackendState.h"
#include "Render/IRenderer.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>
#if __has_include(<cxxabi.h>)
#include <cxxabi.h>
#endif

namespace toy {

namespace {
struct PreviewSwitch
{
    bool enabled = false;
    double next = 0;

    bool Refresh(const char* label, bool changed = false)
    {
        if (ImGui::Checkbox(label, &enabled)) next = 0;
        const double now = ImGui::GetTime();
        if (!enabled || (!changed && now < next)) return false;
        next = now + 1.0 / 30.0;
        return true;
    }
};
}

struct DebugMonitor::PreviewData
{
    PreviewSwitch skeleton, camera, celestial;
    Vector3 sun{}, moon{};
    SkinningPalette scratch;
    std::vector<Vector3> joints;
    std::optional<monitor::CameraDiagram> view;
    std::optional<Vector3> target;
    Vector3 owner = Vector3::Zero;
};

DebugMonitor::~DebugMonitor() = default;

DebugMonitor::DebugMonitor(Application& app)
    : mPreview(std::make_unique<PreviewData>()), mApp(app)
{
    mBackendName = RenderBackendState::Get().IsVK() ? "Vulkan" : "OpenGL";
    mDeviceName = mApp.GetRenderer()->GetDeviceName();
}

void DebugMonitor::SetEnabled(bool enabled)
{
    if (enabled == IsEnabled()) return;
    const bool wasVisible = IsEnabled() || mDetailsEnabled;
    if (enabled)
    {
        auto* gui = ImGuiSystem::Get(mApp);
        if (!gui) return;
        mPanel = gui->RegisterPanel([this] { DrawPerformance(); });
    }
    else mPanel.reset();
    OnVisibilityChanged(wasVisible);
}

void DebugMonitor::SetDetailsEnabled(bool enabled)
{
    if (enabled == mDetailsEnabled) return;
    const bool wasVisible = IsEnabled() || mDetailsEnabled;
    mDetailsEnabled = enabled;
    OnVisibilityChanged(wasVisible);
}

void DebugMonitor::OnVisibilityChanged(bool wasVisible)
{
    // 片方だけを閉じても、残っている表示の履歴と GPU 計測を維持する。
    if (!IsEnabled() && !mDetailsEnabled)
    {
        if (auto* renderer = mApp.GetRenderer()) renderer->SetGpuProfileMode(GpuProfileMode::Off);
        return;
    }
    if (wasVisible) return;
    mNextSample = mSampleCount = 0;
    mSmoothedFPS = mApp.GetDebugStats().FPS;
    SampleStats();
}

void DebugMonitor::SetWireVisible(bool visible)
{
    mApp.SetDebugWireVisible(visible);
}

bool DebugMonitor::IsWireVisible() const
{
    return mApp.IsDebugWireVisible();
}

bool DebugMonitor::AreDebugLinesVisible() const
{
    return mApp.AreDebugLinesVisible();
}

void DebugMonitor::SampleStats()
{
    mRefreshAccum = 0.0f;
    mSnapshot = mApp.GetDebugStats();
    mAssetSnapshot.reset();
    mGpuSnapshot = mApp.GetRenderer()->GetGpuProfile();
    mSnapshot.FPS = mSmoothedFPS;
}

void DebugMonitor::Update()
{
    if (!IsEnabled() && !mDetailsEnabled)
    {
        return;
    }
    const auto& stats = mApp.GetDebugStats();
    const float fps = stats.FPS;
    if (fps <= 0.0f)
    {
        return;
    }

    // 瞬間的な落ち込みを残すためグラフは実測値、見出しは平滑化した値を使う。
    mFPSHistory[mNextSample] = fps;
    mNextSample = (mNextSample + 1) % HistorySize;
    mSampleCount = std::min(mSampleCount + 1, HistorySize);
    mSmoothedFPS = mSmoothedFPS == 0.0f ? fps : mSmoothedFPS * 0.8f + fps * 0.2f;

    mRefreshAccum += stats.DeltaTimeMs * 0.001f;
    if (mRefreshAccum >= mRefreshInterval)
    {
        SampleStats();
    }
}

void DebugMonitor::DrawFPSHistory(const Vector3& color) const
{
    if (mSampleCount < 2)
    {
        return;
    }
    const auto [low, high] = std::minmax_element(mFPSHistory.begin(), mFPSHistory.begin() + mSampleCount);
    const float top = std::max(60.0f, std::ceil(*high / 30.0f) * 30.0f);
    // 一周後は次の書き込み先が最古のサンプル。右端を常に最新にする。
    const int oldest = mSampleCount == HistorySize ? mNextSample : 0;
    ImGui::PushStyleColor(ImGuiCol_PlotLines, ImVec4(color.x, color.y, color.z, 1));
    ImGui::PlotLines("##fps", mFPSHistory.data(), mSampleCount, oldest, nullptr,
                     0.0f, top, {-1, 60});
    ImGui::PopStyleColor();
    ImGui::TextDisabled("%d frames   %.1f - %.1f FPS", mSampleCount, *low, *high);
}

void DebugMonitor::DrawRendererSettings()
{
    // キー操作やシーン遷移で変更された設定も反映するため、値は毎フレーム取得する。
    auto* renderer = mApp.GetRenderer();
    bool vsync = renderer->IsVSyncEnabled();
    bool wire = IsWireVisible();
    bool shadows = renderer->IsShadowEnabled();
    if (ImGui::Checkbox("VSync (F2)", &vsync))
    {
        renderer->SetVSync(vsync);
    }
    ImGui::SameLine(147);
    if (ImGui::Checkbox("Wireframe (F4)", &wire))
    {
        SetWireVisible(wire);
    }
    bool lines = AreDebugLinesVisible();
    if (ImGui::Checkbox("Lines (F5)", &lines)) mApp.SetDebugLinesVisible(lines);
    ImGui::SameLine(147);
    if (ImGui::Checkbox("Shadows (F6)", &shadows))
    {
        renderer->SetShadowEnabled(shadows);
    }
}

void DebugMonitor::DrawGpuTab()
{
    auto& renderer = *mApp.GetRenderer();
    auto& snapshot = mGpuSnapshot;
    const auto& profile = renderer.GetGpuProfile();
    if (profile.capability == GpuProfileMode::Off)
    {
        ImGui::TextDisabled("GPU timing unavailable");
        return;
    }
    bool enabled = profile.mode != GpuProfileMode::Off;
    if (ImGui::Checkbox("GPU profiling", &enabled))
        renderer.SetGpuProfileMode(enabled ? profile.capability : GpuProfileMode::Off);
    if (!enabled) return;

    if (profile.capability == GpuProfileMode::Passes)
    {
        ImGui::SameLine();
        bool details = profile.mode == GpuProfileMode::Passes;
        if (ImGui::Checkbox("Details", &details))
            renderer.SetGpuProfileMode(details ? GpuProfileMode::Passes : GpuProfileMode::Frame);
    }
    else ImGui::TextDisabled("Frame timer only");

    // 最初の計測結果はすぐに表示し、以降は CPU 統計と同じ間隔で更新する。
    if (profile.session != snapshot.session || !snapshot.latest.frame) snapshot = profile;
    const auto& result = snapshot.latest;
    if (profile.missed)
        ImGui::TextDisabled("Missed %llu", static_cast<unsigned long long>(profile.missed));
    if (!result.frame)
    {
        ImGui::TextDisabled("Waiting for GPU results");
        return;
    }
    auto duration = [](double ms) {
        ImGui::SameLine(170);
        if (ms == 0) ImGui::TextDisabled("  unresolved");
        else if (ms < 0.001) ImGui::TextDisabled("  < 0.001 ms");
        else ImGui::Text("%9.3f ms", ms);
    };
    ImGui::TextUnformatted("GPU Frame");
    duration(result.ms);
    ImGui::TextDisabled("Frame %llu   Delay %llu",
        static_cast<unsigned long long>(result.frame),
        static_cast<unsigned long long>(snapshot.frame - result.frame));
    if (result.count && ImGui::TreeNodeEx("GPU passes", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (profile.groupColorScopes) ImGui::TextDisabled("Grouped by render target");
        for (unsigned i = 0; i < result.count; ++i)
        {
            const auto& pass = result.passes[i];
            if (pass.index < 0) ImGui::TextUnformatted(pass.name);
            else ImGui::Text("%s[%d]", pass.name, pass.index);
            duration(pass.ms);
        }
        if (result.omitted) ImGui::TextDisabled("%u omitted", result.omitted);
        ImGui::TreePop();
    }
}

void DebugMonitor::DrawPerformance()
{
    const auto size = ImGui::GetIO().DisplaySize;
    const float width = std::min(220.f, std::max(1.f, size.x - 12));
    ImGui::SetNextWindowPos({std::clamp(mPerformancePosition.x, 0.f, std::max(0.f, size.x - width)),
                             std::clamp(mPerformancePosition.y, 0.f, std::max(0.f, size.y - 40.f))},
                            ImGuiCond_Appearing);
    ImGui::SetNextWindowSize({width, 0});
    ImGui::SetNextWindowBgAlpha(0.76f);
    constexpr auto flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                           ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
    if (ImGui::Begin("###PerformanceMonitor", nullptr, flags))
    {
        ImGui::TextDisabled("%s", mBackendName.c_str());
        ImGui::SameLine();
        ImGui::TextWrapped("%s", mDeviceName.c_str());
        ImGui::TextColored({mTextColor.x, mTextColor.y, mTextColor.z, 1}, "%.1f FPS", mSnapshot.FPS);
        if (mSampleCount > 1)
            ImGui::PlotLines("##FPS", mFPSHistory.data(), mSampleCount,
                             mSampleCount == HistorySize ? mNextSample : 0, nullptr, 0.f, FLT_MAX, {-1, 32});
        const auto timing = [](const char* label, float ms) {
            ImGui::TextUnformatted(label);
            ImGui::SameLine(94);
            ImGui::Text("%7.2f ms", ms);
        };
        timing("Frame", mSnapshot.DeltaTimeMs);
        timing("Update", mSnapshot.UpdateTotalTimeMs);
        timing("Render", mSnapshot.RenderTimeMs);
        const auto& gpu = mApp.GetRenderer()->GetGpuProfile();
        if (gpu.mode != GpuProfileMode::Off && gpu.session == mGpuSnapshot.session && mGpuSnapshot.latest.frame)
            timing("GPU", mGpuSnapshot.latest.ms);
        ImGui::Text("Draw calls");
        ImGui::SameLine(94);
        ImGui::Text("%7d", mSnapshot.DrawCallCount);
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
        const float width = std::min(310.f, std::max(1.f, size.x - 24));
        ImGui::SetNextWindowPos({std::clamp(mPanelPosition.x, 0.f, std::max(0.f, size.x - width)),
                                 std::clamp(mPanelPosition.y, 0.f, std::max(0.f, size.y - 36.f))},
                                ImGuiCond_Appearing);
        ImGui::SetNextWindowSizeConstraints({width, 0}, {width, std::max(1.f, size.y - 20)});
        ImGui::SetNextWindowBgAlpha(0.90f);
        flags |= ImGuiWindowFlags_AlwaysAutoResize;
    }
    const auto& stats = mSnapshot;
    // FPS が変わっても同じウィンドウとして扱う。
    char title[96];
    std::snprintf(title, sizeof(title), "F7  Debug Monitor    %.1f FPS###ToyLibDebugMonitor", stats.FPS);
    if (ImGui::Begin(title, nullptr, flags))
    {
        if (external) ImGui::Text("%.1f FPS", stats.FPS);
        ImGui::TextWrapped("%s", mDeviceName.c_str());
        ImGui::TextDisabled("%s   %d x %d", mBackendName.c_str(), stats.ScreenW, stats.ScreenH);

        if (ImGui::BeginTabBar("MonitorTabs", ImGuiTabBarFlags_FittingPolicyScroll))
        {
            // F7 を閉じると ImGui のコンテキストが作り直されることがある。
            // 再表示したフレームだけ前回の選択を復元し、以後はタブ操作に任せる。
            const bool restore = ImGui::IsWindowAppearing();
            const auto tab = [&](Tab id, const char* label) {
                const auto tabFlags = restore && mSelectedTab == id ? ImGuiTabItemFlags_SetSelected : 0;
                if (!ImGui::BeginTabItem(label, nullptr, tabFlags)) return;
                // SetSelected は次のフレームで反映される。復元中は先頭タブで上書きしない。
                if (!restore) mSelectedTab = id;
                ImGui::EndTabItem();
            };
            tab(Tab::Main, "Main");
            tab(Tab::Render, "Render");
            tab(Tab::GPU, "GPU");
            tab(Tab::Assets, "Assets");
            tab(Tab::Audio, "Audio");
            tab(Tab::Input, "Input");
            tab(Tab::Actors, "Actors");
            tab(Tab::Physics, "Physics");
            tab(Tab::UI, "UI");
            tab(Tab::Camera, "Camera");
            tab(Tab::Animation, "Animation");
            tab(Tab::Particle, "Particle");
            tab(Tab::Environment, "Environment");
            ImGui::EndTabBar();
            switch (mSelectedTab)
            {
                case Tab::Main:   DrawMainTab();   break;
                case Tab::Render: DrawRenderTab(); break;
                case Tab::GPU:    DrawGpuTab();    break;
                case Tab::Assets: DrawAssetsTab(); break;
                case Tab::Audio:  DrawAudioTab();  break;
                case Tab::Environment: DrawEnvironmentTab(); break;
                case Tab::Particle: DrawParticleTab(); break;
                case Tab::Animation: DrawAnimationTab(); break;
                case Tab::Camera: DrawCameraTab(); break;
                case Tab::UI: DrawUITab(); break;
                case Tab::Physics: DrawPhysicsTab(); break;
                case Tab::Actors: DrawActorsTab(); break;
                case Tab::Input:  DrawInputTab();  break;
            }
        }
    }
    const auto pos = ImGui::GetWindowPos();
    if (!external) mPanelPosition = Vector2(pos.x, pos.y);
    ImGui::End();
}

static void DrawCount(const char* label, unsigned long long value)
{
    ImGui::TextUnformatted(label);
    ImGui::SameLine(170);
    ImGui::Text("%9llu", value);
}

void DebugMonitor::DrawMainTab()
{
    const auto timing = [](const char* label, float ms) {
        ImGui::TextUnformatted(label);
        ImGui::SameLine(170);
        ImGui::Text("%9.3f ms", ms);
    };
    DrawFPSHistory(mTextColor);
    timing("Frame", mSnapshot.DeltaTimeMs);
    timing("Update total", mSnapshot.UpdateTotalTimeMs);
    timing("Render", mSnapshot.RenderTimeMs);
    ImGui::Separator();
    DrawCount("Actors", mSnapshot.ActorCount);
    DrawCount("Colliders", mSnapshot.ColliderCount);
    if (ImGui::CollapsingHeader("Update breakdown", ImGuiTreeNodeFlags_DefaultOpen))
    {
        timing("Game", mSnapshot.UpdateGameTimeMs);
        timing("Physics", mSnapshot.PhysicsTimeMs);
        timing("Actors", mSnapshot.ActorUpdateTimeMs);
        timing("Actor finalize", mSnapshot.ActorFinalizeTimeMs);
        timing("Sound", mSnapshot.SoundTimeMs);
        timing("Time of day", mSnapshot.TimeOfDayTimeMs);
        timing("Debug stats", mSnapshot.DebugStatsTimeMs);
    }
}

void DebugMonitor::DrawRenderTab()
{
    DrawRendererSettings();
    ImGui::Separator();
    DrawCount("Draw calls", mSnapshot.DrawCallCount);
    DrawCount("  Shadow calls", mSnapshot.ShadowDrawCallCount);
    DrawCount("Queue items", mSnapshot.DrawObjectCount);
    DrawCount("Captures", mSnapshot.CaptureCount);
    DrawCount("RTT queue items", mSnapshot.OffDrawObjectCount);
    DrawCount("RTT calls", mSnapshot.OffDrawCallCount);
}

namespace {

// 中心が原点。ゲームの上方向を画面上側に合わせる。
void DrawStick(const char* label, const Vector2& value)
{
    const float unit = ImGui::GetFontSize();
    const float w = ImGui::GetContentRegionAvail().x;
    const float radius = std::max(1.f, std::min(2.1f * unit, w * .45f));
    const auto start = ImGui::GetCursorScreenPos();
    const ImVec2 center(start.x + .5f * w, start.y + radius + 2);
    auto* draw = ImGui::GetWindowDrawList();
    const auto line = ImGui::GetColorU32(ImGuiCol_Border);
    const auto accent = ImGui::GetColorU32(ImGuiCol_CheckMark);
    draw->AddCircleFilled(center, radius, ImGui::GetColorU32(ImGuiCol_FrameBg));
    draw->AddCircle(center, radius, line);
    draw->AddLine({center.x - radius, center.y}, {center.x + radius, center.y}, line);
    draw->AddLine({center.x, center.y - radius}, {center.x, center.y + radius}, line);
    const ImVec2 point(center.x + value.x * radius, center.y - value.y * radius);
    draw->AddLine(center, point, accent, 2.f);
    draw->AddCircleFilled(point, unit * .23f, accent);
    ImGui::Dummy({w, 2 * radius + 4});
    ImGui::Text("%s %+.2f %+.2f", label, value.x, value.y);
}

void DrawTrigger(const char* label, float value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%s %.2f", label, value);
    ImGui::ProgressBar(value, {-1, 0}, text);
}

template<class Code>
void DrawDown(const char* label, const ButtonStates<Code>& buttons)
{
    std::string names;
    for (int i = 0; i < static_cast<int>(Code::Count); ++i)
    {
        const auto code = static_cast<Code>(i);
        if (!buttons.Down(code)) continue;
        if (!names.empty()) names += "  ";
        names += InputName(code);
    }
    ImGui::TextWrapped("%s   %s", label, names.empty() ? "-" : names.c_str());
}

} // namespace

static const std::string& DisplayType(std::type_index type)
{
    static std::unordered_map<std::type_index, std::string> names;
    auto [it, inserted] = names.try_emplace(type);
    if (inserted)
    {
        auto& name = it->second;
        name = type.name();
#if __has_include(<cxxabi.h>)
        int status = 0;
        if (char* decoded = abi::__cxa_demangle(type.name(), nullptr, nullptr, &status))
        {
            name = decoded;
            std::free(decoded);
        }
#endif
        if (name.starts_with("class ")) name.erase(0, 6);
        if (name.starts_with("struct ")) name.erase(0, 7);
    }
    return it->second;
}

static std::string FlagNames(uint32_t flags)
{
    static constexpr struct { uint32_t bit; const char* label; } names[] = {
        {C_PLAYER_TEAM, "Player"}, {C_ENEMY_TEAM, "Enemy"}, {C_HURTBOX, "HurtBox"},
        {C_HITBOX, "HitBox"}, {C_WALL, "Wall"}, {C_GROUND, "Ground"}, {C_FOOT, "Foot"},
        {C_CEILING, "Ceiling"}, {C_SENSOR, "Sensor"}, {C_BODY, "Body"}
    };
    std::string text;
    for (const auto& [bit, label] : names)
    {
        if (!(flags & bit)) continue;
        if (!text.empty()) text += " | ";
        text += label;
    }
    return text.empty() ? (flags ? "Custom" : "None") : text;
}

namespace {
constexpr ImU32 CameraColor = IM_COL32(87, 211, 255, 255);
constexpr ImU32 TargetColor = IM_COL32(255, 204, 80, 255);
constexpr ImU32 OwnerColor = IM_COL32(99, 227, 156, 255);

// 視錐台を平面に落とした輪郭。真下を向く場合は視点が輪郭の内側に入る。
void DrawViewHull(ImDrawList& draw, std::array<ImVec2, 8> points)
{
    std::sort(points.begin(), points.end(), [](ImVec2 a, ImVec2 b) {
        return a.x == b.x ? a.y < b.y : a.x < b.x;
    });
    ImVec2 hull[16];
    int count = 0;
    const auto append = [&](ImVec2 p, int start) {
        while (count >= start + 2)
        {
            const auto a = hull[count - 2], b = hull[count - 1];
            if ((b.x-a.x)*(p.y-a.y) > (b.y-a.y)*(p.x-a.x)) break;
            --count;
        }
        hull[count++] = p;
    };
    for (const auto p : points) append(p, 0);
    const int start = count - 1;
    for (int i = 6; i >= 0; --i) append(points[i], start);
    if (--count < 3) return;
    draw.AddConvexPolyFilled(hull, count, IM_COL32(60, 178, 230, 45));
    for (int i = 0; i < count; ++i)
        draw.AddLine(hull[i], hull[(i+1)%count], IM_COL32(87, 211, 255, 155), 1.3f);
}

void DrawCameraPlane(const monitor::CameraDiagram& d, bool side, const std::optional<Vector3>& target, Vector3 owner)
{
    const float font = ImGui::GetFontSize();
    const float width = ImGui::GetContentRegionAvail().x;
    if (width < 6 * font) return;
    const float height = std::clamp(width * .55f, 10 * font, 16 * font);
    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + width, a.y + height);
    ImGui::Dummy({width, height});
    if (!ImGui::IsItemVisible()) return;
    auto& draw = *ImGui::GetWindowDrawList();
    draw.AddRectFilled(a, b, IM_COL32(12, 21, 32, 255), 5.f);
    draw.PushClipRect(a, b, true);
    auto lo = d.Project(d.eye, side), hi = lo;
    const auto include = [&](Vector3 point) {
        const auto p = d.Project(point, side);
        lo.x = std::min(lo.x, p.x);
        lo.y = std::min(lo.y, p.y);
        hi.x = std::max(hi.x, p.x);
        hi.y = std::max(hi.y, p.y);
    };
    for (auto corner : d.corners) include(corner);
    if (target) include(*target);
    const float scale = std::min((width - 3*font) / std::max(.001f, hi.x - lo.x),
                                 (height - 3*font) / std::max(.001f, hi.y - lo.y));
    const ImVec2 center(a.x + width*.5f, a.y + height*.5f + font*.4f);
    const auto screen = [&](Vector3 point) {
        const auto p = d.Project(point, side);
        return ImVec2(center.x + (p.x - (lo.x + hi.x)*.5f)*scale,
                      center.y - (p.y - (lo.y + hi.y)*.5f)*scale);
    };
    const auto zero = screen(Vector3::Zero);
    const float unit = std::exp2(std::ceil(std::log2(1.4f * font / scale)));
    const float step = unit * scale;
    constexpr auto grid = IM_COL32(37, 53, 69, 255);
    constexpr auto axis = IM_COL32(112, 137, 155, 210);
    for (float x = a.x + std::fmod(zero.x - a.x, step); x < b.x; x += step)
        draw.AddLine({x,a.y}, {x,b.y}, grid);
    for (float y = a.y + std::fmod(zero.y - a.y, step); y < b.y; y += step)
        draw.AddLine({a.x,y}, {b.x,y}, grid);
    draw.AddLine({a.x,zero.y}, {b.x,zero.y}, axis);
    if (!side) draw.AddLine({zero.x,a.y}, {zero.x,b.y}, axis);
    std::array<ImVec2, 8> points;
    std::transform(d.corners.begin(), d.corners.end(), points.begin(), screen);
    DrawViewHull(draw, points);

    const auto eye = screen(d.eye), tip = screen(d.eye + d.forward*d.depth);
    const float dx = tip.x - eye.x, dy = tip.y - eye.y;
    const float len = std::hypot(dx, dy);
    if (len > 1.f)
    {
        const float x = dx/len, y = dy/len;
        for (float t = 0; t < len; t += 9.f)
        {
            const float end = std::min(t + 5.f, len);
            draw.AddLine({eye.x+x*t,eye.y+y*t}, {eye.x+x*end,eye.y+y*end}, CameraColor);
        }
        draw.AddTriangleFilled({eye.x+9*x, eye.y+9*y}, {eye.x-5*x-6*y, eye.y-5*y+6*x},
                               {eye.x-5*x+6*y, eye.y-5*y-6*x}, CameraColor);
    }
    else draw.AddCircleFilled(eye, 5.f, CameraColor);
    if (target)
    {
        draw.AddCircle(screen(owner), 8.f, OwnerColor, 0, 2.f);
        draw.AddCircleFilled(screen(*target), 4.f, TargetColor);
    }
    char title[96];
    std::snprintf(title, sizeof(title), "%s    Grid %.3g", side ? "Side   +Y up" : "Top   +Z up", unit);
    draw.AddText({a.x+7,a.y+3}, IM_COL32(196, 214, 227, 255), title);
    const char* right = side ? "Forward >" : "+X >";
    draw.AddText({b.x - ImGui::CalcTextSize(right).x - 7, b.y - font - 4},
                 IM_COL32(196, 214, 227, 255), right);
    draw.PopClipRect();
}
} // namespace

namespace {
// ボーン間にある変換専用ノードは計算には含め、線は最も近い親ボーンまで引く。
void DrawSkeletonDiagram(const Skeleton& rig, const std::vector<Vector3>& joints, bool side)
{
    const float font = ImGui::GetFontSize();
    const float width = ImGui::GetContentRegionAvail().x;
    const float height = 13.f * font;
    if (width < 4.f * font || joints.size() != rig.mEvalNodes.size() || rig.mRootEvalNodeIndex < 0) return;
    const auto origin = ImGui::GetCursorScreenPos();
    ImGui::Dummy({width, height});
    if (!ImGui::IsItemVisible()) return;
    auto& draw = *ImGui::GetWindowDrawList();
    const ImVec2 end(origin.x + width, origin.y + height);
    draw.AddRectFilled(origin, end, IM_COL32(12, 21, 32, 255), 5.f);
    draw.AddText({origin.x+6, origin.y+3}, IM_COL32(190, 210, 226, 255), side ? "Side  Z/Y" : "Front  X/Y");
    const auto horizontal = [side](Vector3 v) { return side ? v.z : v.x; };
    float left = 0, right = 0, low = 0, high = 0;
    bool first = true;
    for (size_t i = 0; i < joints.size(); ++i)
    {
        if (rig.mEvalNodes[i].boneIndices.empty()) continue;
        const float x = horizontal(joints[i]), y = joints[i].y;
        left = first ? x : std::min(left, x);
        right = first ? x : std::max(right, x);
        low = first ? y : std::min(low, y);
        high = first ? y : std::max(high, y);
        first = false;
    }
    const float scale = std::min((width - 2*font) / std::max(.0001f, right-left),
                                 (height - 3*font) / std::max(.0001f, high-low));
    const auto point = [&](int i) {
        return ImVec2(origin.x + width*.5f + (horizontal(joints[i]) - (left+right)*.5f)*scale,
                      origin.y + (height+font)*.5f - (joints[i].y - (low+high)*.5f)*scale);
    };
    const auto visit = [&](auto&& self, int index, int parent) -> void {
        const auto& node = rig.mEvalNodes[index];
        if (!node.boneIndices.empty())
        {
            if (parent >= 0) draw.AddLine(point(parent), point(index), IM_COL32(85, 192, 232, 255), 1.6f);
            draw.AddCircleFilled(point(index), parent < 0 ? 4.f : 2.f,
                parent < 0 ? IM_COL32(255, 196, 75, 255) : IM_COL32(210, 238, 255, 255));
            parent = index;
        }
        for (int child : node.children) self(self, child, parent);
    };
    visit(visit, rig.mRootEvalNodeIndex, -1);
}
} // namespace

void DebugMonitor::DrawEnvironmentTab()
{
    const auto& clock = *mApp.GetTimeOfDaySystem();
    const auto time = clock.GetGameTime();
    ImGui::Text("Day %d   %02d:%02d:%02d   %.2fx   %s", time.day, time.hour, time.minute,
                static_cast<int>(time.second), clock.GetTimeScale(), clock.IsRunning() ? "Running" : "Stopped");
    const auto& env = *mApp.GetEnvironmentSystem();
    if (!env.Active())
    {
        ImGui::TextDisabled("Environment inactive");
        return;
    }
    const auto& d = env.Settings();
    const auto& s = env.State();
    ImGui::Text("Sky %s   Weather %s   Amount %.2f", kit::SkyNames[static_cast<int>(d.sky)],
                kit::WeatherNames[static_cast<int>(d.weather.type)], d.weather.intensity);
    ImGui::Text("Lighting %s   Sun intensity %.2f",
                d.lighting.mode == LightingMode::Automatic ? "Automatic" : "Manual", s.sunIntensity);
    ImGui::Text("Fog %.3f - %.3f", s.fog.MinDist, s.fog.MaxDist);
    ImGui::Text("Rain %.2f   Snow %.2f   Mist %.2f   Flare %.2f",
                s.overlay.rain, s.overlay.snow, s.overlay.mist, s.overlay.flare);

    // 光の進行方向を反転し、観測者から見た天体を XY 平面に投影する。
    auto& preview = *mPreview;
    if (preview.celestial.Refresh("Sun / Moon Preview"))
    {
        preview.sun = s.sunDirection * -1.f;
        preview.moon = s.moonDirection * -1.f;
    }
    if (!preview.celestial.enabled) return;
    const float radius = std::min(105.f, ImGui::GetContentRegionAvail().x * .35f);
    if (radius < 20.f) return;
    const auto origin = ImGui::GetCursorScreenPos();
    const ImVec2 center(origin.x + radius + 10, origin.y + radius + 10);
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddCircle(center, radius, IM_COL32(100,130,150,255));
    draw->AddLine({center.x-radius,center.y}, {center.x+radius,center.y}, IM_COL32(120,160,180,255));
    const auto body = [&](Vector3 v, ImU32 color, const char* label) {
        ImVec2 pos(center.x + radius*v.x, center.y - radius*v.y);
        draw->AddCircleFilled(pos, 6, color);
        draw->AddText({pos.x+9,pos.y-8}, color, label);
    };
    body(preview.sun, IM_COL32(255,200,80,255), "Sun");
    body(preview.moon, IM_COL32(160,200,255,255), "Moon");
    ImGui::Dummy({2*radius+20, 2*radius+20});
    ImGui::TextDisabled("XY projection   /   Horizontal line = horizon");
}

void DebugMonitor::DrawParticleTab()
{
    // SceneEnvironment の単独 Actor も対象にする。参照はフレーム内だけで使用する。
    std::vector<ParticleComponent*> effects;
    size_t capacity = 0, bytes = 0;
    for (auto* visual : mApp.GetRenderer()->VisualComponents())
    {
        if (auto* effect = dynamic_cast<ParticleComponent*>(visual))
        {
            effects.push_back(effect);
            capacity += effect->Emitter().Settings().emission.capacity;
            bytes += effect->BufferBytes();
        }
    }
    ImGui::Text("Emitters  %zu    Capacity  %zu    Buffers  %.1f KiB", effects.size(), capacity, bytes / 1024.);
    if (effects.empty()) return;

    mParticleIndex = std::clamp(mParticleIndex, 0, int(effects.size()) - 1);
    auto label = [&](int i) {
        auto* effect = effects[i];
        return std::to_string(i + 1) + "  " + kit::ParticleModes[int(effect->Emitter().Settings().mode)]
            + "  " + effect->GetOwner()->GetActorID();
    };
    if (ImGui::BeginCombo("Emitter", label(mParticleIndex).c_str()))
    {
        for (int i = 0; i < int(effects.size()); ++i)
            if (ImGui::Selectable(label(i).c_str(), i == mParticleIndex)) mParticleIndex = i;
        ImGui::EndCombo();
    }
    auto* effect = effects[mParticleIndex];
    const auto& emitter = effect->Emitter();
    const auto& d = emitter.Settings();
    constexpr const char* states[] = {"Stopped", "Playing", "Paused", "Draining"};
    ImGui::Text("%s    %s    %.2f s", effect->BackendName(), states[int(emitter.State())], emitter.Elapsed());
    ImGui::Text("Capacity  %u    Buffers  %.1f KiB", d.emission.capacity, effect->BufferBytes() / 1024.);
    ImGui::TextDisabled("Capacity is the configured limit, not a live count.");
    if (d.emission.duration > 0) ImGui::Text("Duration  %.2f s", d.emission.duration);
    else ImGui::TextUnformatted("Duration  unlimited");
    ImGui::Text("Lifetime  %.2f s    Size  %.3f", d.particle.lifetime, d.particle.size);
    if (d.mode != ParticleMode::SnowField)
        ImGui::Text("Rate  %.2f    Ramp  %.2f s", d.emission.rate, d.emission.ramp);
    ImGui::Text("Warm start  %s    Follow camera  %s", d.emission.warmStart ? "yes" : "no",
                d.field.followCamera ? "yes" : "no");
}

void DebugMonitor::DrawAnimationTab()
{
    const auto previousMesh = mAnimationMesh;
    const auto actors = mApp.GetActorManager()->ActorsWith<SkeletalMeshComponent>();
    if (actors.empty())
    {
        ImGui::TextDisabled("No skeletal meshes");
        return;
    }
    auto* selected = mAnimationActor.Resolve();
    const auto current = std::find_if(actors.begin(), actors.end(),
                                      [selected](const auto& h) { return h.Resolve() == selected; });
    if (current == actors.end())
    {
        mAnimationActor = actors.front();
        mAnimationMesh = 0;
    }
    const auto label = [&](size_t i) {
        const auto id = actors[i].Resolve()->GetActorID();
        return std::to_string(i+1) + "  " + (id.empty() ? "Actor" : id);
    };
    const size_t index = current == actors.end() ? 0 : size_t(current - actors.begin());
    if (ImGui::BeginCombo("Actor", label(index).c_str()))
    {
        for (size_t i = 0; i < actors.size(); ++i)
            if (ImGui::Selectable(label(i).c_str(), i == index))
            {
                mAnimationActor = actors[i];
                mAnimationMesh = 0;
            }
        ImGui::EndCombo();
    }
    const auto meshes = mAnimationActor.Resolve()->GetAllComponents<SkeletalMeshComponent>();
    if (meshes.empty()) return;
    mAnimationMesh = std::clamp(mAnimationMesh, 0, int(meshes.size()) - 1);
    if (meshes.size() > 1) ImGui::SliderInt("Mesh", &mAnimationMesh, 0, int(meshes.size()) - 1);
    const auto* skin = meshes[mAnimationMesh];
    const auto* player = skin->Animation();
    if (!player || !skin->GetMesh())
    {
        ImGui::TextDisabled("Mesh not loaded");
        return;
    }
    const auto& rig = skin->GetMesh()->Rig();
    const auto& clips = skin->GetMesh()->GetAnimationClips();
    ImGui::Text("Bones %zu    Clips %zu", rig.mInverseBindMatrices.size(), clips.size());
    const auto clipLabel = [&](int id) {
        if (id < 0 || size_t(id) >= clips.size()) return std::string("Bind pose");
        return std::to_string(id) + "  " + clips[id].mName;
    };
    const int id = player->CurrentClip();
    ImGui::TextWrapped("Current  %s", clipLabel(id).c_str());
    if (id >= 0 && size_t(id) < clips.size())
    {
        const float duration = clips[id].mDurationSeconds;
        ImGui::Text("%.2f / %.2f s    %.2fx", player->GetNormalizedTime()*duration, duration, player->Speed());
        ImGui::ProgressBar(player->GetNormalizedTime(), {-1,0});
        ImGui::Text("%s    Trail %s", player->IsPaused() ? "Paused" : player->IsFinished() ? "Finished" :
                    player->IsLooping() ? "Loop" : "Once", HasFlag(player->GetFlags(), AnimFlags::Trail) ? "On" : "Off");
        if (player->FadeSource() >= 0)
        {
            ImGui::TextWrapped("From  %s", clipLabel(player->FadeSource()).c_str());
            ImGui::ProgressBar(player->FadeWeight(), {-1,0});
        }
    }
    if (rig.mInverseBindMatrices.empty()) return;
    auto& joints = mPreview->joints;
    const bool changed = selected != mAnimationActor.Resolve() || previousMesh != mAnimationMesh ||
                         joints.size() != rig.mEvalNodes.size();
    if (mPreview->skeleton.Refresh("Skeleton Preview", changed))
        SkeletonEvaluator::Evaluate(rig, player->Pose(), mPreview->scratch, &joints);
    if (!mPreview->skeleton.enabled) return;
    if (ImGui::BeginTable("Skeleton", 2))
    {
        ImGui::TableNextColumn();
        DrawSkeletonDiagram(rig, joints, false);
        ImGui::TableNextColumn();
        DrawSkeletonDiagram(rig, joints, true);
        ImGui::EndTable();
    }
}

void DebugMonitor::DrawCameraTab()
{
    const auto& manager = *mApp.GetCameraManager();
    const auto* active = manager.GetActiveCamera();
    const auto vector = [](const char* name, const Vector3& v) {
        ImGui::Text("%s  (%.2f, %.2f, %.2f)", name, v.x, v.y, v.z);
    };

    // 演出・編集時は表示中の視点と選択カメラの追従位置が異なる。
    ImGui::SeparatorText("Current view");
    ImGui::Text("Temporary view  %s", manager.HasTemporaryView() ? "Active" : "Inactive");
    const auto world = mApp.GetRenderer()->GetInvViewMatrix();
    const float distance = active ? (active->GetCameraTarget() - world.GetTranslation()).Length() : 0.f;
    auto& preview = *mPreview;
    const bool refresh = preview.camera.Refresh("Camera Preview", bool(active) != preview.target.has_value());
    // 数値は毎フレーム更新し、視錐台とマーカーは同じ時点の値で描く。
    if (const auto view = monitor::CameraDiagram::Make(world, mApp.GetRenderer()->GetProjectionMatrix(), distance, refresh))
    {
        if (refresh)
        {
            preview.view = view;
            preview.target.reset();
            if (active)
            {
                preview.target = active->GetCameraTarget();
                preview.owner = active->GetOwner()->GetPosition();
            }
        }
        if (preview.camera.enabled && preview.view)
        {
            DrawCameraPlane(*preview.view, false, preview.target, preview.owner);
            DrawCameraPlane(*preview.view, true, preview.target, preview.owner);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(CameraColor), "Camera");
            if (preview.target)
            {
                ImGui::SameLine();
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(TargetColor), "Target");
                ImGui::SameLine();
                ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(OwnerColor), "Owner");
            }
        }
        const auto f = view->forward;
        ImGui::Text("Yaw %.1f   Pitch %.1f", Math::ToDegrees(std::atan2(f.x, f.z)),
                    Math::ToDegrees(std::atan2(f.y, std::hypot(f.x, f.z))));
        if (view->perspective)
            ImGui::Text("FOV H %.1f   V %.1f", view->horizontalFov, view->verticalFov);
        else ImGui::TextUnformatted("Orthographic");
        ImGui::Text("Aspect %.3f   Preview depth %.2f", view->aspect, view->depth);
    }
    vector("Eye", world.GetTranslation());
    vector("Forward", world.GetZAxis());

    ImGui::SeparatorText("Cameras");
    ImGui::Text("Registered  %zu", manager.CameraCount());
    if (!active)
    {
        ImGui::TextDisabled("No active camera");
        return;
    }
    const char* type = dynamic_cast<const FixedCameraComponent*>(active) ? "Fixed" :
                       dynamic_cast<const OrbitCameraComponent*>(active) ? "Orbit" :
                       dynamic_cast<const FollowCameraComponent*>(active) ? "Follow" : "Custom";
    ImGui::Text("Active  %s #%llu%s", type, static_cast<unsigned long long>(active->Handle().id),
                active->GetIsEnabled() ? "" : " (disabled)");
    ImGui::TextWrapped("Owner  %s", active->GetOwner()->GetActorID().c_str());
    const auto& eye = active->GetCameraPosition();
    const auto& target = active->GetCameraTarget();
    vector("Eye", eye);
    vector("Target", target);
    ImGui::Text("Distance  %.2f", (eye - target).Length());
    if (const auto* tracking = dynamic_cast<const TrackingCameraComponent*>(active))
    {
        ImGui::Text("Wall collision  %s", tracking->IsWallCollisionEnabled() ? "Enabled" : "Disabled");
        ImGui::Text("Air Y control  %s", tracking->GetFreezeYInAir() ? "Enabled" : "Disabled");
    }
}

void DebugMonitor::DrawUITab()
{
    const auto& stack = *mApp.GetUIStack();
    const auto screens = stack.Inspect();
    const auto root = GetUIRootRect(mApp.GetRenderer());
    const auto* top = stack.GetTop();
    const auto count = std::count_if(screens.begin(), screens.end(), [](const auto& s) {
        return s.state != UIScreenState::Closing;
    });
    ImGui::Text("Stack %d   Closing %d", int(count), int(screens.size() - count));
    ImGui::TextWrapped("Top  %s", top ? top->GetActorID().c_str() : "-");
    ImGui::Text("Modal %s   Paused %s", stack.HasActiveModal() ? "Yes" : "No",
                stack.IsGamePaused() ? "Yes" : "No");
    ImGui::Text("Input captured  %s", stack.IsInputCaptured() ? "Yes" : "No");
    ImGui::SeparatorText("Logical viewport");
    ImGui::Text("Origin %.1f, %.1f   %.1f x %.1f", root.pos.x, root.pos.y, root.size.x, root.size.y);
    ImGui::SeparatorText("Front to back");
    if (!count) ImGui::TextDisabled("No active screens");
    bool closing = false;
    for (const auto& screen : screens)
    {
        if (!closing && screen.state == UIScreenState::Closing)
        {
            ImGui::SeparatorText("Closing (draw only)");
            closing = true;
        }
        ImGui::PushID(static_cast<int>(&screen - screens.data()));
        if (ImGui::TreeNodeEx(screen.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen,
                              "%d  %s%s", screen.depth, screen.name.c_str(),
                              screen.focused ? "  [Focus]" : ""))
        {
            const char* state = "Hidden";
            switch (screen.state)
            {
                case UIScreenState::Opening: state = "Opening"; break;
                case UIScreenState::Visible: state = "Visible"; break;
                case UIScreenState::Closing: state = "Closing"; break;
                case UIScreenState::Hidden: break;
            }
            ImGui::ProgressBar(screen.progress, ImVec2(-1, 0), state);
            ImGui::Text("Modal %s   Pause %s", screen.modal ? "Yes" : "No",
                        screen.pausesGame ? "Yes" : "No");
            const auto& rect = screen.rect;
            ImGui::Text("Pos %.1f, %.1f", rect.pos.x, rect.pos.y);
            ImGui::Text("Size %.1f x %.1f", rect.size.x, rect.size.y);
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
}

void DebugMonitor::DrawPhysicsTab()
{
    const auto& world = *mApp.GetPhysWorld();
    const auto& stats = world.Stats();
    const auto& terrain = world.Terrain();
    const auto colliders = world.InspectColliders();
    size_t enabled = 0, triggers = 0;
    for (const auto& c : colliders)
    {
        enabled += c.enabled;
        triggers += c.trigger;
    }
    ImGui::Text("Colliders %zu   Triggers %zu", colliders.size(), triggers);
    ImGui::Text("Enabled %zu   Disabled %zu", enabled, colliders.size() - enabled);
    ImGui::SeparatorText("Collision / frame");
    DrawCount("Candidate pairs", stats.candidates);
    DrawCount("OBB tests", stats.narrowTests);
    DrawCount("Contacts", stats.contacts);
    DrawCount("Pushbacks", stats.pushbacks);
    ImGui::SeparatorText("Queries / frame");
    DrawCount("Ray / wall", stats.rays);
    DrawCount("Sphere", stats.spheres);
    DrawCount("Ground", stats.ground);
    DrawCount("View", stats.views);
    ImGui::SeparatorText("Terrain");
    ImGui::Text("Polygons %zu   Grid %d x %d", terrain.PolygonCount(), terrain.Columns(), terrain.Rows());
    ImGui::SeparatorText("Colliders");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##physicsSearch", "ID, actor or flags", mPhysicsSearch, sizeof(mPhysicsSearch));
    constexpr const char* filters[] = {"All", "Enabled", "Disabled", "Triggers", "Touching"};
    ImGui::Combo("Show", &mPhysicsFilter, filters, IM_ARRAYSIZE(filters));
    ImGuiTextFilter search(mPhysicsSearch);
    std::unordered_map<uint64_t, std::string> labels;
    for (const auto& c : colliders)
        labels.emplace(c.id, "#" + std::to_string(c.id) + " " +
            (c.owner == "Unnamed Actor" ? DisplayType(c.ownerType) : c.owner));

    size_t shown = 0;
    for (const auto& c : colliders)
    {
        if ((mPhysicsFilter == 1 && !c.enabled) || (mPhysicsFilter == 2 && c.enabled) ||
            (mPhysicsFilter == 3 && !c.trigger) || (mPhysicsFilter == 4 && c.contacts.empty())) continue;
        const auto& label = labels.at(c.id);
        const auto flags = FlagNames(c.flags);
        if (search.IsActive() && !search.PassFilter((label + " " + DisplayType(c.ownerType) + " " + flags).c_str()))
            continue;
        ++shown;
        if (ImGui::TreeNode(label.c_str(), "%s%s%s (%zu)", label.c_str(),
                            c.enabled ? "" : " [off]", c.trigger ? " [T]" : "", c.contacts.size()))
        {
            ImGui::TextWrapped("Owner  %s", DisplayType(c.ownerType).c_str());
            ImGui::TextWrapped("%s  (0x%08X)", flags.c_str(), static_cast<unsigned>(c.flags));
            for (auto id : c.contacts)
                if (auto it = labels.find(id); it != labels.end())
                    ImGui::TextWrapped("Contact  %s", it->second.c_str());
            ImGui::TreePop();
        }
    }
    if (!shown) ImGui::TextDisabled("No matching colliders");
}

void DebugMonitor::DrawActorsTab()
{
    const auto actors = mApp.GetActorManager()->Inspect();
    constexpr const char* filters[] = {"All", "Active", "Paused", "Dead", "Pending"};
    int counts[5]{};
    size_t total = 0;
    for (const auto& actor : actors)
    {
        ++counts[1 + static_cast<int>(actor.state)];
        if (actor.pending) ++counts[4];
        total += actor.components.size();
    }
    ImGui::Text("Actors %zu   Components %zu", actors.size(), total);
    ImGui::TextWrapped("Active %d   Paused %d   Dead %d   Pending %d",
                       counts[1], counts[2], counts[3], counts[4]);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##search", "ID, actor or component", mActorSearch, sizeof(mActorSearch));
    ImGui::Combo("State", &mActorFilter, filters, IM_ARRAYSIZE(filters));
    ImGuiTextFilter search(mActorSearch);
    int shown = 0;
    for (const auto& actor : actors)
    {
        const int state = 1 + static_cast<int>(actor.state);
        if (mActorFilter == 4 ? !actor.pending : mActorFilter && mActorFilter != state) continue;
        const auto& type = DisplayType(actor.type);
        if (search.IsActive())
        {
            std::string text = actor.id + " " + type;
            for (const auto& component : actor.components) text += " " + DisplayType(component.type);
            if (!search.PassFilter(text.c_str())) continue;
        }
        ++shown;
        ImGui::PushID(static_cast<int>(&actor - actors.data()));
        const auto& label = actor.id == "Unnamed Actor" ? type : actor.id;
        if (ImGui::TreeNode(label.c_str(), "%s (%zu)  %s%s", label.c_str(), actor.components.size(),
                            filters[state], actor.pending ? " / Pending" : ""))
        {
            ImGui::TextWrapped("%s", type.c_str());
            const auto& p = actor.position;
            const auto& q = actor.rotation;
            ImGui::Text("Pos %.2f %.2f %.2f", p.x, p.y, p.z);
            ImGui::TextWrapped("Rot %.2f %.2f %.2f %.2f", q.x, q.y, q.z, q.w);
            ImGui::Text("Scale %.2f", actor.scale);
            for (const auto& component : actor.components)
                ImGui::TextWrapped("%d  %s%s", component.order, DisplayType(component.type).c_str(),
                                   component.tickEnabled ? "" : " (tick off)");
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
    if (!shown) ImGui::TextDisabled("No matching actors");
}

void DebugMonitor::DrawInputTab()
{
    const auto& system = *mApp.GetInputSystem();
    const auto& input = system.State();
    const auto& capture = system.Capture();
    const auto& mouse = input.Mouse;
    const auto& pad = input.Gamepad;
    const char* target = capture.auxiliary ? "Tool window" : capture.modal ? "Modal UI"
                       : capture.text ? "Text input" : capture.keyboard || capture.mouse ? "ImGui" : "Gameplay";
    ImGui::Text("Focus   %s", target);
    ImGui::TextDisabled("Modal %s   Text %s", capture.modal ? "on" : "off", capture.text ? "on" : "off");
    if (capture.keyboard) ImGui::TextDisabled("Keyboard   Captured");
    else DrawDown("Keyboard", input.Keyboard);

    ImGui::SeparatorText("Mouse");
    if (capture.mouse) ImGui::TextDisabled("Captured");
    else
    {
        ImGui::Text("Position %5.0f %5.0f", mouse.Position().x, mouse.Position().y);
        ImGui::Text("Delta    %5.1f %5.1f", mouse.Delta().x, mouse.Delta().y);
        ImGui::Text("Wheel    %5.1f %5.1f", mouse.Wheel().x, mouse.Wheel().y);
        DrawDown("Buttons", mouse);
    }

    ImGui::SeparatorText("Gamepad");
    if (!pad.IsConnected()) ImGui::TextDisabled("Disconnected");
    else
    {
        ImGui::TextWrapped("%s", pad.Name().empty() ? "Connected" : pad.Name().c_str());
        if (ImGui::BeginTable("##sticks", 2, ImGuiTableFlags_SizingStretchSame))
        {
            ImGui::TableNextColumn();
            DrawStick("L", pad.LeftStick());
            DrawTrigger("LT", pad.LeftTrigger());
            ImGui::TableNextColumn();
            DrawStick("R", pad.RightStick());
            DrawTrigger("RT", pad.RightTrigger());
            ImGui::EndTable();
        }
        DrawDown("Buttons", pad);
    }

    ImGui::SeparatorText("Logical buttons");
    if (ImGui::BeginTable("##bindings", 3, ImGuiTableFlags_RowBg))
    {
        ImGui::TableSetupColumn("Button");
        ImGui::TableSetupColumn("State");
        ImGui::TableSetupColumn("Binding");
        ImGui::TableHeadersRow();
        for (int i = 0; i < static_cast<int>(Button::Count); ++i)
        {
            const auto button = static_cast<Button>(i);
            const auto state = input.State(button);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(InputName(button));
            ImGui::TableNextColumn();
            if (state == ButtonState::Idle) ImGui::TextDisabled("-");
            else ImGui::TextColored(ImGui::GetStyleColorVec4(ImGuiCol_CheckMark), "%s",
                    state == ButtonState::Pressed ? "Pressed" : state == ButtonState::Held ? "Held" : "Released");
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", system.ButtonLabel(button).c_str());
        }
        ImGui::EndTable();
    }
}

void DebugMonitor::DrawAudioTab()
{
    const auto stats = mApp.GetAudioSystem()->GetStats();
    ImGui::Text("OpenAL   %s", stats.ready ? "Ready" : "Unavailable");
    ImGui::Text("Master   %.0f%%", stats.masterVolume * 100.f);
    ImGui::Text("BGM      %.0f%%   %s", stats.musicVolume * 100.f, stats.musicEnabled ? "On" : "Off");
    ImGui::Separator();
    const auto track = [](const char* label, const AudioStats::Track& slot) {
        const char* state = slot.playing ? "Playing" : slot.paused ? "Paused" : "Idle";
        ImGui::Text("%s   %s", label, state);
        if (!slot.file.empty()) ImGui::TextWrapped("%s", slot.file.c_str());
    };
    track("Scene", stats.scene);
    track("Override", stats.overrideTrack);
    track("Preview", stats.preview);
    ImGui::Separator();
    ImGui::Text("New effects   %s", stats.effectsEnabled ? "On" : "Off");
    DrawCount("One-shot", stats.oneShots);
    DrawCount("Component", stats.components);
    DrawCount("Playing sources", stats.oneShots + stats.components +
              stats.scene.playing + stats.overrideTrack.playing + stats.preview.playing);
}

void DebugMonitor::DrawAssetsTab()
{
    // 選択中だけ他の統計と同じ間隔で集計し、毎フレームの全件走査を避ける。
    if (!mAssetSnapshot) mAssetSnapshot = mApp.GetAssetManager()->GetStats();
    const auto& assets = *mAssetSnapshot;
    DrawCount("Textures", assets.textures);
    DrawCount("Meshes", assets.meshes);
    DrawCount("Sound effects", assets.soundEffects);
    DrawCount("Music", assets.music);
    DrawCount("Fonts", assets.fonts);
    DrawCount("Cache only", assets.unused);
    ImGui::Separator();
    DrawCount("Cache hits", assets.hits);
    DrawCount("Cache misses", assets.misses);
    DrawCount("Load failures", assets.failures);
}

void DebugMonitor::ProcessInput(const InputState& state)
{
    if (state.Keyboard.Pressed(toy::Key::F3))
    {
        SetEnabled(!IsEnabled());
    }

    if (state.Keyboard.Pressed(toy::Key::F7))
    {
        SetDetailsEnabled(!IsDetailsEnabled());
    }

    if (state.Keyboard.Pressed(toy::Key::F4))
    {
        SetWireVisible(!IsWireVisible());
    }

    if (state.Keyboard.Pressed(toy::Key::F5))
    {
        mApp.SetDebugLinesVisible(!AreDebugLinesVisible());
    }

    if (state.Keyboard.Pressed(toy::Key::F6))
    {
        if (auto* renderer = mApp.GetRenderer())
        {
            renderer->SetShadowEnabled(!renderer->IsShadowEnabled());
        }
    }

    if (state.Keyboard.Pressed(toy::Key::F2))
    {
        auto* renderer = mApp.GetRenderer();
        if (renderer)
        {
            renderer->SetVSync(!renderer->IsVSyncEnabled());
        }
    }
}

} // namespace toy
