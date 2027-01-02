#include "GearUI/Theme.h"
#include "GearDebug/DebugMonitor.h"
#include "Engine/Core/Application.h"
#include "Render/IRenderer.h"
#include "Graphics/Mesh/SkeletalMeshComponent.h"
#include "Asset/Geometry/Mesh.h"
#include "Engine/Core/ActorManager.h"
#include "CameraDiagram.h"
#include "Camera/CameraManager.h"
#include "Camera/FixedCameraComponent.h"
#include "Camera/FollowCameraComponent.h"
#include "Camera/OrbitCameraComponent.h"
#include "KitScene/Environment/SceneEnvironment.h"
#include "Environment/EnvironmentSystem.h"
#include "Render/RenderBackendState.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "GearUI/Text.h"

using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

namespace {
struct PreviewSwitch
{
    bool enabled{};
    double next{};

    // 図の再計算は表示中だけ最大 30 回/秒を目安に行う。対象の変更時は次の更新時刻を待たない。
    bool Refresh(const char* label, bool changed = false)
    {
        if (ImGui::Checkbox(label, &enabled))
        {
            next = 0;
        }
        const double now = ImGui::GetTime();
        if (!enabled || (!changed && now < next))
        {
            return false;
        }
        next = now + 1.0 / 30.0;
        return true;
    }
};
}

struct DebugMonitor::PreviewData
{
    PreviewSwitch skeleton{true};
    PreviewSwitch camera{true};
    PreviewSwitch celestial;
    Vector3 sun{}, moon{};
    SkinningPalette scratch;
    std::vector<Vector3> joints;
    std::optional<monitor::CameraDiagram> view;
    std::optional<Vector3> target;
    Vector3 owner{};
};

DebugMonitor::~DebugMonitor()
{
    SetEnabled(false);
}

DebugMonitor::DebugMonitor(Application& app)
    : mPreview(std::make_unique<PreviewData>()), mApp(app)
{
    mBackendName = RenderBackendState::Get().IsVK() ? "Vulkan" : "OpenGL";
    mDeviceName = mApp.GetRenderer()->GetDeviceName();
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
            if ((b.x-a.x)*(p.y-a.y) > (b.y-a.y)*(p.x-a.x))
            {
                break;
            }
            --count;
        }
        hull[count++] = p;
    };
    for (const auto p : points)
    {
        append(p, 0);
    }
    const int start = count - 1;
    for (int i = 6; i >= 0; --i)
    {
        append(points[i], start);
    }
    if (--count < 3)
    {
        return;
    }
    draw.AddConvexPolyFilled(hull, count, IM_COL32(60, 178, 230, 45));
    for (int i = 0; i < count; ++i)
    {
        draw.AddLine(hull[i], hull[(i+1)%count], IM_COL32(87, 211, 255, 155), 1.3f);
    }
}

void DrawCameraPlane(const monitor::CameraDiagram& d, bool side, const std::optional<Vector3>& target, Vector3 owner)
{
    const float font = ImGui::GetFontSize();
    const float width = ImGui::GetContentRegionAvail().x;
    if (width < 6 * font)
    {
        return;
    }
    const float height = std::clamp(width * .55f, 10 * font, 16 * font);
    const ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + width, a.y + height);
    ImGui::Dummy({width, height});
    if (!ImGui::IsItemVisible())
    {
        return;
    }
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
    for (auto corner : d.corners)
    {
        include(corner);
    }
    if (target)
    {
        include(*target);
    }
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
    {
        draw.AddLine({x,a.y}, {x,b.y}, grid);
    }
    for (float y = a.y + std::fmod(zero.y - a.y, step); y < b.y; y += step)
    {
        draw.AddLine({a.x,y}, {b.x,y}, grid);
    }
    draw.AddLine({a.x,zero.y}, {b.x,zero.y}, axis);
    if (!side)
    {
        draw.AddLine({zero.x,a.y}, {zero.x,b.y}, axis);
    }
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
    else
    {
        draw.AddCircleFilled(eye, 5.f, CameraColor);
    }
    if (target)
    {
        draw.AddCircle(screen(owner), 8.f, OwnerColor, 0, 2.f);
        draw.AddCircleFilled(screen(*target), 4.f, TargetColor);
    }
    char title[96];
    std::snprintf(title, sizeof(title), Tr("%s    Grid %.3g"), side ? Tr("Side   +Y up") : Tr("Top   +Z up"), unit);
    draw.AddText({a.x+7,a.y+3}, IM_COL32(196, 214, 227, 255), title);
    const char* right = side ? Tr("Forward >") : "+X >";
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
    if (width < 4.f * font || joints.size() != rig.mEvalNodes.size() || rig.mRootEvalNodeIndex < 0)
    {
        return;
    }
    const auto origin = ImGui::GetCursorScreenPos();
    ImGui::Dummy({width, height});
    if (!ImGui::IsItemVisible())
    {
        return;
    }
    auto& draw = *ImGui::GetWindowDrawList();
    const ImVec2 end(origin.x + width, origin.y + height);
    draw.AddRectFilled(origin, end, IM_COL32(12, 21, 32, 255), 5.f);
    draw.AddText({origin.x+6, origin.y+3}, IM_COL32(190, 210, 226, 255), side ? Tr("Side  Z/Y") : Tr("Front  X/Y"));
    const auto horizontal = [side](Vector3 v) { return side ? v.z : v.x; };
    float left = 0, right = 0, low = 0, high = 0;
    bool first = true;
    for (size_t i = 0; i < joints.size(); ++i)
    {
        if (rig.mEvalNodes[i].boneIndices.empty())
        {
            continue;
        }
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
            if (parent >= 0)
            {
                draw.AddLine(point(parent), point(index), IM_COL32(85, 192, 232, 255), 1.6f);
            }
            draw.AddCircleFilled(point(index), parent < 0 ? 4.f : 2.f,
                parent < 0 ? IM_COL32(255, 196, 75, 255) : IM_COL32(210, 238, 255, 255));
            parent = index;
        }
        for (int child : node.children)
        {
            self(self, child, parent);
        }
    };
    visit(visit, rig.mRootEvalNodeIndex, -1);
}
} // namespace

void DebugMonitor::DrawEnvironmentTab()
{
    const auto& clock = *mApp.GetTimeOfDaySystem();
    const auto time = clock.GetGameTime();
    ImGui::Text(Tr("Day %d   %02d:%02d:%02d   %.2fx   %s"), time.day, time.hour, time.minute,
                static_cast<int>(time.second), clock.GetTimeScale(), clock.IsRunning() ? Tr("Running##clock") : Tr("Stopped"));
    const auto& env = *mApp.GetEnvironmentSystem();
    if (!env.Active())
    {
        ImGui::TextDisabled("%s", Tr("Environment inactive"));
        return;
    }
    const auto& d = env.Settings();
    const auto& s = env.State();
    ImGui::Text(Tr("Sky %s   Weather %s   Amount %.2f"), Tr(kit::SkyNames[static_cast<int>(d.sky)]),
                Tr(kit::WeatherNames[static_cast<int>(d.weather.type)]), d.weather.intensity);
    if (env.WeatherFadeRemaining() > 0.f)
    {
        ImGui::Text(Tr("Weather fade to %s   %.2f s remaining"),
                    Tr(kit::WeatherNames[static_cast<int>(d.weather.type)]), env.WeatherFadeRemaining());
    }
    ImGui::Text(Tr("Lighting %s   Sun intensity %.2f"),
                d.lighting.mode == LightingMode::Automatic ? Tr("Automatic") : Tr("Manual"), s.sunIntensity);
    ImGui::Text(Tr("Fog %.3f - %.3f"), s.fog.MinDist, s.fog.MaxDist);
    ImGui::Text(Tr("Rain %.2f   Snow %.2f   Mist %.2f   Flare %.2f"),
                s.overlay.rain, s.overlay.snow, s.overlay.mist, s.overlay.flare);

    // 光の進行方向を反転し、観測者から見た天体を XY 平面に投影する。
    auto& preview = *mPreview;
    if (preview.celestial.Refresh(Label("Sun / Moon Preview")))
    {
        preview.sun = s.sunDirection * -1.f;
        preview.moon = s.moonDirection * -1.f;
    }
    if (!preview.celestial.enabled)
    {
        return;
    }
    const float radius = std::min(105.f, ImGui::GetContentRegionAvail().x * .35f);
    if (radius < 20.f)
    {
        return;
    }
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
    body(preview.sun, IM_COL32(255,200,80,255), Tr("Sun"));
    body(preview.moon, IM_COL32(160,200,255,255), Tr("Moon"));
    ImGui::Dummy({2*radius+20, 2*radius+20});
    ImGui::TextDisabled("%s", Tr("XY projection   /   Horizontal line = horizon"));
}

void DebugMonitor::DrawAnimationTab()
{
    const auto previousMesh = mAnimationMesh;
    const auto actors = mApp.GetActorManager()->ActorsWith<SkeletalMeshComponent>();
    if (actors.empty())
    {
        ImGui::TextDisabled("%s", Tr("No skeletal meshes"));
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
        return std::to_string(i+1) + "  " + (id.empty() ? Tr("Actor") : id);
    };
    const size_t index = current == actors.end() ? 0 : size_t(current - actors.begin());
    if (ImGui::BeginCombo(Label("Actor"), label(index).c_str()))
    {
        for (size_t i = 0; i < actors.size(); ++i)
        {
            if (ImGui::Selectable(label(i).c_str(), i == index))
            {
                mAnimationActor = actors[i];
                mAnimationMesh = 0;
            }
        }
        ImGui::EndCombo();
    }
    const auto meshes = mAnimationActor.Resolve()->GetAllComponents<SkeletalMeshComponent>();
    if (meshes.empty())
    {
        return;
    }
    mAnimationMesh = std::clamp(mAnimationMesh, 0, int(meshes.size()) - 1);
    if (meshes.size() > 1)
    {
        ImGui::SliderInt(Label("Mesh"), &mAnimationMesh, 0, int(meshes.size()) - 1);
    }
    const auto* skin = meshes[mAnimationMesh];
    const auto* player = skin->Animation();
    if (!player || !skin->GetMesh())
    {
        ImGui::TextDisabled("%s", Tr("Mesh not loaded"));
        return;
    }
    const auto& rig = skin->GetMesh()->Rig();
    const auto& clips = skin->GetMesh()->GetAnimationClips();
    ImGui::Text(Tr("Bones %zu    Clips %zu"), rig.mInverseBindMatrices.size(), clips.size());
    const auto clipLabel = [&](int id) {
        if (id < 0 || size_t(id) >= clips.size())
        {
            return std::string(Tr("Bind pose"));
        }
        return std::to_string(id) + "  " + clips[id].mName;
    };
    const int id = player->CurrentClip();
    ImGui::TextWrapped(Tr("Current  %s"), clipLabel(id).c_str());
    if (id >= 0 && size_t(id) < clips.size())
    {
        const float duration = clips[id].mDurationSeconds;
        ImGui::Text("%.2f / %.2f s    %.2fx", player->GetNormalizedTime()*duration, duration, player->Speed());
        ImGui::ProgressBar(player->GetNormalizedTime(), {-1,0});
        ImGui::Text(Tr("%s    Trail %s"), player->IsPaused() ? Tr("Paused") : player->IsFinished() ? Tr("Finished") :
                    player->IsLooping() ? Tr("Loop") : Tr("Once"), HasFlag(player->GetFlags(), AnimFlags::Trail) ? Tr("On") : Tr("Off"));
        if (player->FadeSource() >= 0)
        {
            ImGui::TextWrapped(Tr("From  %s"), clipLabel(player->FadeSource()).c_str());
            ImGui::ProgressBar(player->FadeWeight(), {-1,0});
        }
    }
    if (rig.mInverseBindMatrices.empty())
    {
        return;
    }
    auto& joints = mPreview->joints;
    const bool changed = selected != mAnimationActor.Resolve() || previousMesh != mAnimationMesh ||
                         joints.size() != rig.mEvalNodes.size();
    if (mPreview->skeleton.Refresh(Label("Skeleton Preview"), changed))
    {
        SkeletonEvaluator::Evaluate(rig, player->Pose(), mPreview->scratch, &joints);
    }
    if (!mPreview->skeleton.enabled)
    {
        return;
    }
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
    ImGui::SeparatorText(Tr("Current view"));
    ImGui::Text(Tr("Temporary view  %s"), manager.HasTemporaryView() ? Tr("Active") : Tr("Inactive"));
    const auto world = mApp.GetRenderer()->GetInvViewMatrix();
    const float distance = active ? (active->GetCameraTarget() - world.GetTranslation()).Length() : 0.f;
    auto& preview = *mPreview;
    const bool refresh = preview.camera.Refresh(Label("Camera Preview"), bool(active) != preview.target.has_value());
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
            ImGui::TextColored(theme::GuideLabel(CameraColor), "%s", Tr("Camera"));
            if (preview.target)
            {
                ImGui::SameLine();
                ImGui::TextColored(theme::GuideLabel(TargetColor), "%s", Tr("Target##Camera"));
                ImGui::SameLine();
                ImGui::TextColored(theme::GuideLabel(OwnerColor), "%s", Tr("Owner"));
            }
        }
        const auto f = view->forward;
        ImGui::Text(Tr("Yaw %.1f   Pitch %.1f"), Math::ToDegrees(std::atan2(f.x, f.z)),
                    Math::ToDegrees(std::atan2(f.y, std::hypot(f.x, f.z))));
        if (view->perspective)
        {
            ImGui::Text(Tr("FOV H %.1f   V %.1f"), view->horizontalFov, view->verticalFov);
        }
        else
        {
            ImGui::TextUnformatted(Tr("Orthographic"));
        }
        ImGui::Text(Tr("Aspect %.3f   Preview depth %.2f"), view->aspect, view->depth);
    }
    vector(Tr("Eye"), world.GetTranslation());
    vector(Tr("Forward"), world.GetZAxis());

    ImGui::SeparatorText(Tr("Cameras"));
    ImGui::Text(Tr("Registered  %zu"), manager.CameraCount());
    if (!active)
    {
        ImGui::TextDisabled("%s", Tr("No active camera"));
        return;
    }
    const char* type = dynamic_cast<const FixedCameraComponent*>(active) ? "Fixed" :
                       dynamic_cast<const OrbitCameraComponent*>(active) ? "Orbit" :
                       dynamic_cast<const FollowCameraComponent*>(active) ? "Follow" : "Custom";
    ImGui::Text(Tr("Active  %s #%llu%s"), Tr(type), static_cast<unsigned long long>(active->Handle().id),
                active->GetIsEnabled() ? "" : Tr(" (disabled)"));
    ImGui::TextWrapped(Tr("Owner  %s"), active->GetOwner()->GetActorID().c_str());
    const auto& eye = active->GetCameraPosition();
    const auto& target = active->GetCameraTarget();
    vector(Tr("Eye"), eye);
    vector(Tr("Target##Camera"), target);
    ImGui::Text(Tr("Distance  %.2f"), (eye - target).Length());
    if (const auto* tracking = dynamic_cast<const TrackingCameraComponent*>(active))
    {
        ImGui::Text(Tr("Wall collision  %s"), tracking->IsWallCollisionEnabled() ? Tr("Enabled") : Tr("Disabled"));
        ImGui::Text(Tr("Air Y control  %s"), tracking->GetFreezeYInAir() ? Tr("Enabled") : Tr("Disabled"));
    }
}

} // namespace toy::kit::gear
