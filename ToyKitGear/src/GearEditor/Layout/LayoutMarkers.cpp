#include "Camera/CameraManager.h"
#include "../SceneViewerSession.h"

namespace toy::kit::gear {

// 編集対象を画面座標に投影し、マーカーの選択やドラッグを配置データに反映する。
void SceneViewer::DrawMarker()
{
    if (!mSession)
    {
        return;
    }
    auto& drag = mSession->placementDrag;
    if (!HasFocus())
    {
        drag.reset();
        return;
    }
    if (mTab == SceneEditorTab::HUD)
    {
        mSession->hud->DrawOverlay(*GetApp());
        mSession->hud->Preview(mSession->owner->Hud(), GetUIRootRect(GetApp()->GetRenderer()));
        return;
    }
    // HUD と同様、Tab でパネルを隠しても配置点の描画とドラッグを続ける。
    if (mTab != SceneEditorTab::Layout)
    {
        drag.reset();
        return;
    }
    auto& session = *mSession;
    auto* renderer = GetApp()->GetRenderer();
    auto* draw = ImGui::GetBackgroundDrawList();
    const auto* viewport = ImGui::GetMainViewport();
    if (viewport->Size.x <= 0 || viewport->Size.y <= 0)
    {
        return;
    }
    const bool interactive = session.overhead && SDL_GetKeyboardFocus() == GetApp()->GetSDLWindow()
        && ImGui::IsMousePosValid() && !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow)
        && !ImGui::IsAnyItemActive() && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
    if (session.overhead)
    {
        auto& map = session.overview;
        const float aspect = viewport->Size.x / viewport->Size.y;
        if (!session.savedProjection)
        {
            session.savedProjection = renderer->GetProjectionMatrix();
            if (auto lighting = renderer->GetLightingManager())
            {
                session.savedAtmosphere = lighting->IsAtmosphereEnabled();
                lighting->SetAtmosphereEnabled(false);
            }
        }
        if (session.fit)
        {
            map.Fit(session.draft, session.PreviewArea(), aspect, 1 - std::abs(session.panelShift));
            session.fit = false;
        }
        auto& draft = session.draft;
        if (drag && (!interactive || !draft.selected || drag->group != draft.group || drag->index != draft.index ||
                     (!ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseReleased(ImGuiMouseButton_Left))))
        {
            drag.reset();
        }
        if (drag)
        {
            // 閾値未満のクリックは選択のみ。解放フレームの移動量も反映する。
            const auto delta = ImGui::GetMouseDragDelta(ImGuiMouseButton_Left);
            const auto next = map.DragPosition(drag->start, Vector2(delta.x, delta.y), viewport->Size.y);
            auto& row = draft.Current();
            if (next != row.Position())
            {
                row.Move(next);
                session.dirty = true;
                session.Preview(row);
            }
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                drag.reset();
            }
        }
        else if (interactive)
        {
            const auto& io = ImGui::GetIO();
            map.zoom = std::clamp(map.zoom * std::pow(1.15f, io.MouseWheel), .25f, 10.f);
            if (ImGui::IsMouseDragging(ImGuiMouseButton_Right))
            {
                map.center += Vector3(-io.MouseDelta.x, 0, io.MouseDelta.y) * (map.height / map.zoom / viewport->Size.y);
            }
        }
        GetApp()->GetCameraManager()->SetManualView(map.View(aspect, session.panelShift));
        renderer->SetProjectionMatrix(map.Projection(aspect));
    }
    else if (session.draft.selected)
    {
        const auto target = session.PlacementPosition(session.draft.Current());
        const float a = Math::ToRadians(session.angle);
        const auto eye = target + Vector3(std::sin(a), 0.6f, std::cos(a)) * session.distance;
        GetApp()->GetCameraManager()->SetManualView(Matrix4::CreateLookAt(eye, target, Vector3::UnitY));
        const auto center = viewport->GetCenter();
        constexpr auto color = IM_COL32(255, 205, 60, 255);
        draw->AddCircle(center, 16, color, 0, 2);
        draw->AddCircleFilled(center, 3, color);
    }

    if (renderer->GetScreenWidth() <= 0 || renderer->GetScreenHeight() <= 0)
    {
        return;
    }
    auto screen = [&](Vector2 p) {
        return ImVec2(viewport->Pos.x + p.x * viewport->Size.x / renderer->GetScreenWidth(),
                      viewport->Pos.y + p.y * viewport->Size.y / renderer->GetScreenHeight());
    };
    if (session.overhead)
    {
        auto& draft = session.draft;
        auto project = [&](Vector3 p) { return screen(renderer->WorldToScreen(p).screen); };
        if (const auto& area = session.PreviewArea())
        {
            const auto a = project(area->min), b = project(area->max);
            if (renderer->WorldToScreen(area->min).visible && renderer->WorldToScreen(area->max).visible)
            {
                draw->AddRect({a.x, b.y}, {b.x, a.y}, IM_COL32(120, 220, 255, 200), 0.f, 2.f);
            }
        }
        constexpr auto pathColor = IM_COL32(255, 190, 75, 230);
        for (const auto& [name, points] : draft.PatrolGroups(LayoutDraft::PatrolFilter::Assigned))
        {
            for (size_t i = 0; i < points.size(); ++i)
            {
                const auto& from = points[i];
                const auto& to = points[(i + 1) % points.size()];
                if (!renderer->WorldToScreen(from).visible || !renderer->WorldToScreen(to).visible)
                {
                    continue;
                }
                auto a = project(from), b = project(to);
                const float length = std::hypot(b.x - a.x, b.y - a.y);
                if (length < 20)
                {
                    continue;
                }
                const float x = (b.x - a.x) / length, y = (b.y - a.y) / length;
                draw->AddLine(a, b, pathColor, 2);
                const ImVec2 tip{b.x - x * 10, b.y - y * 10};
                draw->AddTriangleFilled(tip, {tip.x - x*9 + y*5, tip.y - y*9 - x*5},
                    {tip.x - x*9 - y*5, tip.y - y*9 + x*5}, pathColor);
            }
        }

        const auto mouse = ImGui::GetMousePos();
        const bool picking = interactive && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        float closest = 14;
        for (size_t i = 0; i < draft.groups.size(); ++i)
        {
            const auto& group = draft.groups[i];
            for (size_t j = 0; j < group.rows.size(); ++j)
            {
                const auto& row = group.rows[j];
                const auto point = renderer->WorldToScreen(row.Position());
                if (!point.visible)
                {
                    continue;
                }
                const auto p = screen(point.screen);
                if (group.kind != LayoutDraft::Marker)
                {
                    draw->AddCircleFilled(p, 6, IM_COL32(20, 30, 40, 220));
                    draw->AddCircleFilled(p, 4, IM_COL32(235, 245, 255, 255));
                }
                const bool selected = draft.selected && draft.group == i && draft.index == j;
                if (selected)
                {
                    draw->AddCircle(p, 12, IM_COL32(255, 212, 70, 255), 0, 3);
                }
                if (!picking)
                {
                    continue;
                }
                const float distance = std::hypot(mouse.x - p.x, mouse.y - p.y);
                // 重なった点では一覧から選んだ配置を優先する。
                if (distance < closest || (selected && distance == closest))
                {
                    closest = distance;
                    drag = Session::PlacementDrag{i, j, row.Position()};
                }
            }
        }
        if (picking && drag)
        {
            draft.group = drag->group;
            draft.index = drag->index;
            draft.selected = session.reveal = true;
        }
    }
    constexpr auto color = IM_COL32(70, 240, 220, 255);
    for (const auto& group : session.draft.groups)
    {
        if (group.kind != LayoutDraft::Marker)
        {
            continue;
        }
        for (const auto& row : group.rows)
        {
            const auto pos = row.Position();
            const auto point = renderer->WorldToScreen(pos);
            if (!point.visible)
            {
                continue;
            }
            const auto p = screen(point.screen);
            draw->AddCircle(p, 7, color, 0, 2);
            const float yaw = Math::ToRadians(row.data.value("yaw", MarkerDesc{}.yaw));
            const auto tip = renderer->WorldToScreen(pos + Vector3(std::sin(yaw), 0, std::cos(yaw)));
            if (tip.visible)
            {
                draw->AddLine(p, screen(tip.screen), color, 2);
                draw->AddCircleFilled(screen(tip.screen), 3, color);
            }
            const auto& id = row.data.at("id").get_ref<const std::string&>();
            draw->AddText({p.x + 11, p.y - 21}, IM_COL32_BLACK, id.c_str());
            draw->AddText({p.x + 10, p.y - 22}, color, id.c_str());
        }
    }
}

} // namespace toy::kit::gear
