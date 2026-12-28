#pragma once
#include "ToyLib.h"
#include "Camera/CameraManager.h"
#include "Render/LightingManager.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>

namespace studio::assets {
inline float Sidebar() { return std::min(260.f, ImGui::GetIO().DisplaySize.x * .22f); }

inline void PlacePreview(ImVec2 size, float inspector)
{
    ImGui::SetNextWindowPos({Sidebar(), 0});
    ImGui::SetNextWindowSize({std::max(1.f, size.x - inspector - Sidebar()), size.y});
}

// Keep projection, picking and guides in full-window coordinates.
inline Matrix4 Projection(toy::Application& app, ImVec2 size, float left, float right,
                          float fov = 0, float nearZ = .01f, float farZ = 2000.f)
{
    auto* renderer = app.GetRenderer();
    auto proj = Matrix4::CreatePerspectiveFOV(Math::ToRadians(fov > 0 ? fov : renderer->GetPerspectiveFov()),
                                               size.x, size.y, nearZ, farZ);
    proj.mat[2][0] = (left - right) / size.x;
    renderer->SetProjectionMatrix(proj);
    return proj;
}

inline void DefaultLighting(toy::Application& app)
{
    auto* renderer = app.GetRenderer();
    renderer->SetClearColor(Vector3(.07f, .095f, .13f));
    auto lights = renderer->GetLightingManager();
    lights->SetAmbientColor(Vector3(.65f,.65f,.65f));
    lights->SetDirectionalLight({
        .Position = Vector3(-4,8,5), .DiffuseColor = Vector3(.65f,.62f,.58f), .SpecColor = Vector3(.2f,.2f,.2f)});
}

inline void ReleaseActor(toy::Actor*& actor)
{
    if (actor)
    {
        actor->DestroyActor();
    }
    actor = nullptr;
}

inline Matrix4 Orbit(toy::Application& app, const Vector3& target, float& yaw, float& pitch, float& distance)
{
    auto area = ImGui::GetContentRegionAvail();
    ImGui::InvisibleButton("Orbit", {std::max(1.f, area.x), std::max(1.f, area.y)});
    const auto& io = ImGui::GetIO();
    if (ImGui::IsItemActive())
    {
        yaw += io.MouseDelta.x * .01f;
        pitch = std::clamp(pitch + io.MouseDelta.y * .01f, -1.54f, 1.54f);
    }
    if (ImGui::IsItemHovered())
    {
        distance = std::max(.05f, distance * std::pow(.85f, io.MouseWheel));
    }
    const Vector3 dir(std::sin(yaw)*std::cos(pitch), std::sin(pitch), std::cos(yaw)*std::cos(pitch));
    auto view = Matrix4::CreateLookAt(target + dir * distance, target, Vector3::UnitY);
    app.GetCameraManager()->SetManualView(view);
    return view;
}
}
