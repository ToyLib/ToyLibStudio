#include "GearUI/Theme.h"
#include "GearEditor/Environment/LocalLightEditor.h"
#include "GearEditor/PreviewGuides.h"
#include <imgui_stdlib.h>
#include "GearUI/Text.h"

using toy::kit::gear::Items;
using toy::kit::gear::Label;
using toy::kit::gear::Tr;

namespace toy::kit::gear {

bool EditLocalLight(LocalLightDesc& p)
{
    const auto before = p;
    ImGui::Checkbox(Label("Enabled"), &p.enabled);
    ImGui::InputText(Label("Name"), &p.name);
    int type = static_cast<int>(p.type);
    if (ImGui::Combo(Label("Type"), &type, Items("Point\0Spot\0")))
    {
        p.type = static_cast<LocalLightType>(type);
        p.castShadow = false;
    }
    ImGui::DragFloat3(Label("Position"), &p.position.x, .05f);
    if (p.type == LocalLightType::Spot)
    {
        ImGui::Checkbox(Label("Cast shadow"), &p.castShadow);
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("%s", Tr("At most 2 spot lights can cast shadows at once."));
        }
        ImGui::DragFloat3(Label("Target"), &p.target.x, .05f);
        ImGui::SliderFloat(Label("Outer angle"), &p.outerAngle, 0, 90, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        p.innerAngle = std::min(p.innerAngle, p.outerAngle);
        ImGui::SliderFloat(Label("Inner angle"), &p.innerAngle, 0, p.outerAngle, "%.1f", ImGuiSliderFlags_AlwaysClamp);
        if ((p.target - p.position).LengthSq() <= 1.e-8f)
        {
            ImGui::TextColored(toy::kit::gear::theme::Error(), "%s", Tr("Target must differ from position"));
            p.target = before.target;
            p.position = before.position;
            if (p.position == p.target)
            {
                p.target.y -= 1.f;
            }
        }
    }
    ImGui::PushItemWidth(210);
    float rgb[] = {p.color.x, p.color.y, p.color.z};
    if (ImGui::ColorEdit3(Label("Color"), rgb, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR))
    {
        p.color = Vector3(std::max(0.f, rgb[0]), std::max(0.f, rgb[1]), std::max(0.f, rgb[2]));
    }
    auto edit = [](const char* name, float& field, float speed, float minimum = 0.f) {
        float value = field;
        if (ImGui::DragFloat(name, &value, speed, 0, 0, "%.3f") && std::isfinite(value))
        {
            field = std::max(minimum, value);
        }
    };
    edit(Label("Intensity"), p.intensity, .05f);
    edit(Label("Radius"), p.radius, .2f);
    if (ImGui::TreeNode(Label("Attenuation")))
    {
        edit(Label("Constant"), p.constant, .01f, .001f);
        edit(Label("Linear"), p.linear, .001f);
        edit(Label("Quadratic"), p.quadratic, .001f);
        ImGui::TreePop();
    }
    ImGui::PopItemWidth();
    return before != p;
}

void DrawLightGuide(const studio::PreviewGuides& view, const LocalLightDesc& d, const Matrix4& world)
{
    const auto center = Vector3::Transform(d.position, world);
    const auto target = Vector3::Transform(d.target, world);
    constexpr auto gold = IM_COL32(255, 194, 70, 190);
    constexpr auto cyan = IM_COL32(80, 229, 255, 180);
    auto ring = [&](Vector3 axis, float angle, ImU32 color, bool cone) {
        const auto u = Vector3::Normalize(Vector3::Cross(axis, std::abs(axis.y) < .9f ? Vector3::UnitY : Vector3::UnitX));
        const auto v = Vector3::Cross(axis, u);
        const float t = Math::ToRadians(angle);
        auto point = [&](float a) {
            return center + (axis * std::cos(t) + (u * std::cos(a) + v * std::sin(a)) * std::sin(t)) * d.radius;
        };
        auto prev = point(0);
        for (int i = 1; i <= 48; ++i)
        {
            auto next = point(Math::ToRadians(360.f * i / 48));
            view.Line(prev, next, color);
            if (cone && i % 12 == 0)
            {
                view.Line(center, next, color);
            }
            prev = next;
        }
    };
    if (d.type == LocalLightType::Point)
    {
        for (auto axis : {Vector3::UnitX, Vector3::UnitY, Vector3::UnitZ})
        {
            ring(axis, 90, gold, false);
        }
    }
    else
    {
        view.Line(center, target, cyan);
        auto axis = Vector3::Normalize(target - center);
        ring(axis, d.innerAngle, cyan, true);
        ring(axis, d.outerAngle, gold, true);
    }
}
}
