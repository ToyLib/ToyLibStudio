#pragma once

#include "AppearancePanel.h"
#include "LightPanel.h"
#include "MarkerPanel.h"
#include "RuntimePreview.h"
#include "Guides.h"
#include "AssetDesigner/Preview.h"
#include "Animation/AnimationPlayer.h"

namespace character_designer
{
inline constexpr ImU32 kHurtColor{IM_COL32(255, 205, 72, 255)};

struct CharacterViewport
{
    bool showGrid{true};
    bool showAxes{true};
    Vector3 targetPosition{0, 0, 8};
    bool testTop{true};
    float testRadius{18};
    toy::Cube meshBounds{};
    bool showBody{true};
    bool showHurt{};
    bool showAttack{};
    bool showSensor{};
    bool top{};
    float angle{};
    float height{1.6f};
    float distance{8};

    void TestViewport(const ImVec2& size, float width, const Matrix4& projection, RuntimePreview* preview, const std::string& label,
                      toy::Application& app, const CharacterDesc& character, const MarkerPanel& markers,
                      toy::SkeletalMeshComponent* skin)
    {
        const auto& io = ImGui::GetIO();
        const auto& body = preview->Body();
        const float w = size.x - width - studio::assets::Sidebar();
        ImGui::Text("%s   /   %s", label.c_str(), testTop ? Tr("Click to move the target") : Tr("Drag to orbit"));
        const auto area = ImGui::GetContentRegionAvail();
        ImGui::InvisibleButton("Test area", {std::max(area.x, 1.f), std::max(area.y, 1.f)});
        Matrix4 view;
        if (testTop)
        {
            if (ImGui::IsItemHovered())
            {
                testRadius = std::clamp(testRadius - io.MouseWheel, 5.f, 70.f);
            }
            // 真上から +Z を上に表示。ガイドと同じ投影倍率でマウスを地面のXZへ戻す。
            const float scale = std::max(projection.mat[0][0] * size.x / w, projection.mat[1][1]);
            const float elevation = testRadius * scale;
            view = Matrix4::CreateLookAt(Vector3(0, elevation, 0), Vector3::Zero, Vector3::UnitZ);
            if (preview->HasTarget() && ImGui::IsItemActive())
            {
                const float x = (2 * (io.MousePos.x - studio::assets::Sidebar()) - w) / (size.x * projection.mat[0][0]);
                const float z = (1 - 2 * io.MousePos.y / size.y) / projection.mat[1][1];
                preview->MoveTarget(Vector3(x * elevation, 0, z * elevation));
                targetPosition = preview->TargetPosition();
            }
        }
        else
        {
            if (ImGui::IsItemActive())
            {
                angle += io.MouseDelta.x * .01f;
            }
            if (ImGui::IsItemHovered())
            {
                distance = std::clamp(distance - io.MouseWheel, 2.f, 30.f);
            }
            const Vector3 at = body.GetPosition() + Vector3(0, height, 0);
            view = Matrix4::CreateLookAt(at + Vector3(std::sin(angle) * distance, 3, std::cos(angle) * distance),
                                         at, Vector3::UnitY);
        }
        app.GetCameraManager()->SetManualView(view);
        Guides world{view, projection, size, ImGui::GetWindowDrawList()};
        if (showGrid)
        {
            world.Grid(48);
        }
        if (showAxes)
        {
            world.Axes();
        }
        if (const auto leap = preview->Leap())
        {
            world.Line(leap->origin, leap->destination, NearColor);
            world.Line(leap->destination, leap->destination + Vector3::UnitY, NearColor);
            world.Line(leap->origin, body.GetPosition(), VisionColor);
        }
        if (const auto cast = preview->Cast())
        {
            world.Line(cast->origin, cast->aim, NearColor);
            world.Line(cast->aim, cast->aim + Vector3::UnitY, VisionColor);
        }
        if (const auto guard = body.InspectGuard())
        {
            const auto center = body.GetPosition() + Vector3::UnitY * .05f;
            const auto forward = guard->forward;
            const Vector3 side(forward.z, 0, -forward.x);
            const auto color = guard->ready ? VisionColor : NearColor;
            auto previous = center;
            for (int i = 0; i <= 48; ++i)
            {
                const float angle = Math::ToRadians(guard->angleDeg * (i / 48.f - .5f));
                const auto point = center + (forward * std::cos(angle) + side * std::sin(angle)) * 2.f;
                world.Line(previous, point, color);
                previous = point;
            }
            world.Line(previous, center, color);
        }
        if (const auto dodge = preview->Dodge())
        {
            world.Line(dodge->origin, dodge->destination, NearColor);
            world.Line(dodge->destination, dodge->destination + Vector3::UnitY, NearColor);
            world.Line(dodge->origin, body.GetPosition(), dodge->protectedNow ? VisionColor : BodyColor);
        }
        else if (const auto goal = preview->Destination())
        {
            const Vector3 center(goal->x, 0, goal->z);
            world.Line(body.GetPosition(), center, NearColor);
            world.Line(center, center + Vector3::UnitY, NearColor);
            Guides arrival{Matrix4::CreateTranslation(center) * view, projection, size, world.draw};
            arrival.Range(goal->stopDistance);
        }
        if (preview->HasTarget())
        {
            const auto target = preview->TargetPosition();
            constexpr auto color = IM_COL32(255, 136, 210, 255);
            world.Line(target - Vector3::UnitX, target + Vector3::UnitX, color);
            world.Line(target - Vector3::UnitZ, target + Vector3::UnitZ, color);
            world.Line(target, target + Vector3(0, 3.5f, 0), color);
        }
        if (body.IsDespawned())
        {
            return;
        }
        // 本体のローカル座標で作った判定と視野を、移動・回転後の位置に重ねる。
        Guides local{body.GetWorldTransform() * view, projection, size, world.draw};
        local.Line(Vector3::Zero, Vector3(0, 0, 2), VisionColor);
        DrawGuides(local, testTop, character, markers, skin, preview);
    }

    void DrawGuides(const Guides& guides, bool overhead, const CharacterDesc& character,
                    const MarkerPanel& markers, toy::SkeletalMeshComponent* skin, RuntimePreview* runtimeTest)
    {
        const auto& c = character;
        if (markers.visible)
        {
            for (size_t i = 0; i < c.markers.size(); ++i)
            {
                guides.Marker(c.markers[i], i == markers.selected);
            }
        }
        if (showSensor)
        {
            guides.Sensor(c, overhead);
        }
        if (showBody)
        {
            guides.Box(ColliderBounds(meshBounds, c.scale, c.body), BodyColor);
        }
        const auto drawPart = [&](const auto& part, ImU32 color)
        {
            if (part.bone.empty())
            {
                guides.Box(ColliderBounds(meshBounds, c.scale, part.box), color);
                return;
            }
            auto* model = skin;
            if (runtimeTest)
            {
                auto* actor = runtimeTest->Body().GetActorHandle().Resolve();
                model = actor ? actor->GetComponent<toy::SkeletalMeshComponent>() : nullptr;
            }
            Matrix4 bone;
            if (!model || !model->BoneWorld(part.bone, bone))
            {
                return;
            }
            if (runtimeTest)
            {
                auto inverse = runtimeTest->Body().GetWorldTransform();
                inverse.Invert();
                bone *= inverse;
            }
            auto local = guides;
            local.view = bone * guides.view;
            const auto& p = part.box.offset;
            const auto& s = part.box.scale;
            const Vector3 center(p[0], p[1], p[2]);
            const Vector3 radius(s[0], s[1], s[2]);
            local.Box({center - radius, center + radius}, color);
        };
        if (showHurt)
        {
            for (const auto& part : c.hurtboxes)
            {
                drawPart(part, kHurtColor);
            }
        }
        if (showAttack && c.combat)
        {
            if (runtimeTest)
            {
                guides.Range(runtimeTest->AttackRange());
            }
            for (size_t i = 0; i < c.combat->hitboxes.size(); ++i)
            {
                const auto& part = c.combat->hitboxes[i];
                bool active = true;
                if (runtimeTest)
                {
                    const auto boxes = runtimeTest->Body().Hitboxes();
                    active = i < boxes.size() && boxes[i]->GetEnabled();
                }
                else if (const auto* animation = skin->Animation())
                {
                    for (const auto& window : c.combat->windows)
                    {
                        if (window.clip == animation->CurrentClip())
                        {
                            const float t = animation->GetNormalizedTime();
                            active = t >= window.start && t < window.end &&
                                std::ranges::find(window.hitboxes, part.id) != window.hitboxes.end();
                            if (active)
                            {
                                break;
                            }
                        }
                    }
                }
                drawPart(part, active ? AttackColor : IM_COL32(255, 112, 86, 100));
            }
        }
    }

    void Draw(const ImVec2& size, float width, toy::Application& app, const CharacterDesc& character,
              toy::SkeletalMeshComponent* skin, AppearancePanel& appearance, LightPanel& lightPanel,
              const MarkerPanel& markers, RuntimePreview* runtimeTest)
    {
        const auto& io = ImGui::GetIO();
        const auto& c = character;
        appearance.PreviewRendering().Resolve(c.id).Apply(*skin);
        skin->SetGlowColor(appearance.PreviewGlow(c));
        skin->SetLocalScale(c.scale);
        skin->SetYawOffset(Math::ToRadians(c.yaw));
        // 統合表示は投影中心だけを左へ移す。ガイドも同じ投影行列を使う。
        const auto projection = studio::assets::Projection(app, size, studio::assets::Sidebar(), width);
        if (runtimeTest)
        {
            TestViewport(size, width, projection, runtimeTest, runtimeTest->Machine().Current(),
                         app, character, markers, skin);
            return;
        }
        Matrix4 view;
        if (top)
        {
            ImGui::TextUnformatted(Tr("Top view (forward is +Z)"));
            // サイドパネルを除いた表示領域に、全方位の近距離判定も含めて収める。
            const float r = NearRadius(c);
            const float extent = std::max(r, c.vision.distance * std::sin(Math::ToRadians(c.vision.fov * .5f)));
            const float dx = extent * projection.mat[0][0] * size.x / (size.x - width - studio::assets::Sidebar());
            const float dy = (c.vision.distance + r) * .5f * projection.mat[1][1];
            const Vector3 target(0, 0, (c.vision.distance - r) * .5f);
            const float above = std::max(meshBounds.max.y * c.scale + 2, 1.2f * std::max(dx, dy));
            view = Matrix4::CreateLookAt(target + Vector3(0, above, 0), target, Vector3::UnitZ);
        }
        else
        {
            ImGui::TextUnformatted(Tr("Drag to orbit / Scroll to zoom"));
            const auto area = ImGui::GetContentRegionAvail();
            ImGui::InvisibleButton(Label("Orbit"), {std::max(area.x, 1.f), std::max(area.y, 1.f)});
            if (ImGui::IsItemActive())
            {
                angle += io.MouseDelta.x * .01f;
            }
            if (ImGui::IsItemHovered())
            {
                distance = std::clamp(distance - io.MouseWheel, 2.f, 30.f);
            }
            const Vector3 at(0, height, 0);
            const Vector3 eye = at + Vector3(std::sin(angle) * distance, 0.5f, std::cos(angle) * distance);
            view = Matrix4::CreateLookAt(eye, at, Vector3::UnitY);
        }
        app.GetCameraManager()->SetManualView(view);
        if (!skin->GetMesh())
        {
            return;
        }
        Guides guides{view, projection, size, ImGui::GetWindowDrawList()};
        if (showGrid)
        {
            guides.Grid(top ? c.vision.distance : distance);
        }
        if (showAxes)
        {
            guides.Axes();
        }
        lightPanel.DrawGuides(guides, c.appearance.lights);
        DrawGuides(guides, top, character, markers, skin, nullptr);
    }
};
}
