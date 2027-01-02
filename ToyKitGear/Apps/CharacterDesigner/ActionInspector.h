#pragma once

#include "Project.h"
#include "KitCharacter/Actions/Combat/DodgeAction.h"
#include "KitCharacter/Actions/Combat/CastPreset.h"
#include "KitCharacter/Actions/Combat/MeleeAction.h"
#include <imgui.h>
#include "GearUI/Text.h"

using toy::kit::gear::Tr;

namespace character_designer {
using toy::kit::gear::Label;

// Private to a single preview. No scene effects, no changes to the saved loadout.
struct ActionLab
{
    static bool GroundTrial(const rt::ActionSpec& spec)
    {
        return spec.preset == "Orbit" || spec.preset == "MoveToTarget" || spec.argument == rt::ActionArgument::Guard;
    }

    static bool SupportsTrial(const rt::ActionSpec& spec)
    {
        return (spec.preset == "Heal" && !spec.catalogOngoing) || GroundTrial(spec) || spec.preset == "AreaAttack" || spec.preset == "Cast" || spec.preset == "LeapAttack" || spec.preset == "Wait" ||
               (spec.preset == "PlayMotion" && spec.argument == rt::ActionArgument::None);
    }

    rt::WaitRequest wait{};
    rt::OrbitRequest orbit{};
    rt::MoveToRequest approach{};
    rt::DodgeRequest direction{1.f, 0.f};

    static void EditDirection(rt::DodgeRequest& request)
    {
        float axis[]{request.x, request.z};
        if (ImGui::DragFloat2(Label("Dodge XZ (right, forward)"), axis, .05f, -1.f, 1.f))
        {
            request = {axis[0], axis[1]};
        }
    }

    rt::MoveToRequest destination{2.f, 0.f};
    std::optional<rt::MoveToRequest> lastDestination;

    static void EditDestination(rt::MoveToRequest& goal)
    {
        float point[]{goal.x, goal.z};
        if (ImGui::DragFloat2(Label("Destination XZ"), point, .1f, -48.f, 48.f))
        {
            goal.x = point[0];
            goal.z = point[1];
        }
        ImGui::DragFloat(Label("Speed"), &goal.speed, .1f, .01f, 100.f);
        ImGui::DragFloat(Label("Stop distance"), &goal.stopDistance, .05f, .05f, 48.f);
        ImGui::DragFloat(Label("Timeout (s)"), &goal.timeout, .1f, .01f, 600.f);
    }

    // 指定時間だけ実行中になるテスト用アクション。割り込みの挙動を確認するときに使う。
    struct Timer final : rt::ActionInstance
    {
        float remaining;
        explicit Timer(float duration) : remaining(duration) {}
        rt::ActionStatus Update(toy::kit::Character&, float dt) override
        {
            remaining -= dt;
            return remaining > 0 ? rt::ActionStatus::Running : rt::ActionStatus::Completed;
        }
    };
    // テスト画面から渡されたアクション要求を、振る舞いの更新中に発行する。
    struct Driver final : rt::Behavior
    {
        ActionLab& lab;
        explicit Driver(ActionLab& source) : lab(source) {}
        void Tick(rt::BehaviorContext& ctx, float) override
        {
            for (auto& id : lab.pending)
            {
                const auto argument = ctx.controller.actions.at(id).argument;
                if (argument == rt::ActionArgument::Wait)
                {
                    ctx.Request(id, nullptr, {}, {}, {}, {}, {}, {}, lab.wait);
                }
                else if (argument == rt::ActionArgument::Orbit)
                {
                    ctx.Request(id, nullptr, {}, {}, {}, {}, {}, {}, {}, lab.orbit);
                }
                else if (argument == rt::ActionArgument::MoveToTarget)
                {
                    ctx.Request(id, nullptr, {}, {}, {}, lab.approach);
                }
                else if (argument == rt::ActionArgument::Dodge)
                {
                    if (ctx.Request(id, nullptr, {}, {}, {}, {}, lab.direction).handle)
                    {
                        lab.lastDestination.reset();
                    }
                }
                else if (ctx.controller.actions.at(id).argument == rt::ActionArgument::MoveTo)
                {
                    if (ctx.Request(id, nullptr, {}, {}, {}, lab.destination).handle)
                    {
                        lab.lastDestination = lab.destination;
                    }
                }
                else
                {
                    ctx.Request(id);
                }
            }
            lab.pending.clear();
            if (lab.cancel)
            {
                ctx.Cancel(std::exchange(lab.cancel, 0));
            }
        }
    };

    std::vector<std::string> pending;
    std::string singleCancelable;
    rt::ActionHandle cancel{};
    bool enabled{};

    void Install(const CharacterDesc& data, rt::CharacterRegistry& registry, rt::StateGraph& graph)
    {
        enabled = true;
        std::vector<std::string> required;
        auto add = [&](std::string id, std::string slot, float duration, int priority) {
            rt::ActionSpec spec{id, Tr("Preview timer"), {}};
            spec.policy = {{slot}, priority, true, false, false, duration};
            spec.create = [duration] { return std::make_unique<Timer>(duration); };
            registry.RegisterAction(std::move(spec));
            required.push_back(id);
        };
        add("Preview.Cast", "UpperBody", 4, 0);
        add("Preview.Slash", "UpperBody", 2, 1);
        add("Preview.Stride", "Movement", 4, 0);
        for (const auto& [id, spec] : registry.actions)
        {
            if (ActionLab::SupportsTrial(spec) || spec.argument == rt::ActionArgument::MoveTo || spec.argument == rt::ActionArgument::Dodge)
            {
                required.push_back(id);
            }
        }
        registry.behaviors["Preview.Driver"] = {std::move(required), [this](const auto&) {
            return std::make_unique<Driver>(*this);
        }};
        graph = {registry.GraphId(data), "Lab", {{"Lab", "Preview.Driver", {}, {}}}, {}};
    }

    void Draw(const rt::ActionController& controller)
    {
        if (enabled)
        {
            ImGui::SeparatorText(Tr("Action Lab"));
            ImGui::TextWrapped("%s", Tr("Test timer. Stride runs in parallel during Cast, and Slash interrupts it. No effects or costs."));
            for (auto id : {"Cast", "Stride", "Slash"})
            {
                if (ImGui::Button(id))
                {
                    pending.push_back(std::string("Preview.") + id);
                }
                ImGui::SameLine();
            }
            ImGui::TextDisabled(Tr("Queued %zu"), pending.size());
            for (const auto& [id, spec] : controller.actions)
            {
                ImGui::PushID(id.c_str());
                if (spec.argument == rt::ActionArgument::Wait)
                {
                    ImGui::DragFloat(Label("Duration (s)"), &wait.duration, .05f, 0.f, 600.f);
                }
                else if (spec.argument == rt::ActionArgument::MoveToTarget)
                {
                    ImGui::DragFloat(Label("Speed"), &approach.speed, .1f, .01f, 100.f);
                    ImGui::DragFloat(Label("Stop distance"), &approach.stopDistance, .05f, .05f, 48.f);
                    ImGui::DragFloat(Label("Timeout (s)"), &approach.timeout, .1f, .01f, 600.f);
                }
                else if (spec.argument == rt::ActionArgument::Orbit)
                {
                    ImGui::DragFloat(Label("Duration (s)"), &orbit.duration, .05f, .01f, 600.f);
                    ImGui::DragFloat(Label("Speed"), &orbit.speed, .1f, .01f, 100.f);
                    ImGui::DragFloat(Label("Orbit radius (0 = keep)"), &orbit.radius, .1f, 0.f, 48.f);
                    bool left = orbit.side < 0;
                    if (ImGui::Checkbox(Label("Orbit left"), &left))
                    {
                        orbit.side = left ? -1 : 1;
                    }
                    ImGui::Checkbox(Label("Reverse at wall"), &orbit.reverse);
                }
                ImGui::PopID();
                if (ActionLab::SupportsTrial(spec) && ImGui::Button(id.c_str()))
                {
                    pending.push_back(id);
                }
            }
            if (controller.actions.contains("ToyKit.Dodge"))
            {
                EditDirection(direction);
                for (const auto& [id, spec] : controller.actions)
                {
                    if (spec.argument == rt::ActionArgument::Dodge && ImGui::Button(id.c_str()))
                    {
                        pending.push_back(id);
                    }
                }
            }
            if (controller.actions.contains("ToyKit.MoveTo"))
            {
                EditDestination(destination);
                for (const auto& [id, spec] : controller.actions)
                {
                    if (spec.argument == rt::ActionArgument::MoveTo && ImGui::Button(id.c_str()))
                    {
                        pending.push_back(id);
                    }
                }
            }
        }
        if (controller.Active().empty() && controller.History().empty() && !enabled)
        {
            return;
        }
        ImGui::SeparatorText(Tr("Ongoing Actions"));
        if (controller.Active().empty())
        {
            ImGui::TextDisabled("%s", Tr("No active actions"));
        }
        for (const auto& [key, exec] : controller.Active())
        {
            const auto& run = exec.run;
            const auto& policy = controller.actions.at(run.id).policy;
            ImGui::TextWrapped("#%lld  %s / %s   %s", static_cast<long long>(key),
                               run.owner.c_str(), run.id.c_str(), rt::StatusName(run.status));
            std::string channels;
            for (const auto& slot : policy.channels)
            {
                channels += (channels.empty() ? "" : " + ") + slot;
            }
            ImGui::TextDisabled("%s   Priority %d   %.2fs", channels.c_str(), policy.priority, run.elapsed);
            if (policy.duration > 0)
            {
                ImGui::ProgressBar(std::min(1.f, run.elapsed / policy.duration));
            }
            if ((enabled || run.id == singleCancelable) && ImGui::SmallButton(("Cancel##" + run.id).c_str()))
            {
                cancel = key;
            }
        }
        if (ImGui::TreeNode(Label("Action history")))
        {
            for (auto it = controller.History().rbegin(); it != controller.History().rend(); ++it)
            {
                ImGui::TextWrapped("#%lld  %s / %s   %.2fs  %s  %s", static_cast<long long>(it->handle),
                                   it->owner.c_str(), it->id.c_str(), it->elapsed, rt::StatusName(it->status),
                                   it->reason != rt::StatusName(it->status) ? it->reason.c_str() : "");
            }
            ImGui::TreePop();
        }
    }
};
}
