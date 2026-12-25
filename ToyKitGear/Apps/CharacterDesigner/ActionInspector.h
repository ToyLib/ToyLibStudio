#pragma once

#include "Project.h"
#include <imgui.h>
#include "GearUI/Text.h"

using toy::kit::gear::Tr;

namespace character_designer {
using toy::kit::gear::Label;

// Private to a single preview. No scene effects, no changes to the saved loadout.
struct ActionLab
{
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
                ctx.Request(id);
            }
            lab.pending.clear();
            if (lab.cancel)
            {
                ctx.Cancel(std::exchange(lab.cancel, 0));
            }
        }
    };

    std::vector<std::string> pending;
    rt::ActionHandle cancel = 0;
    bool enabled = false;

    void Install(const CharacterDesc& data, rt::CharacterRegistry& registry, rt::StateGraph& graph)
    {
        enabled = true;
        std::vector<std::string> required;
        auto add = [&](std::string id, std::string slot, float duration, int priority) {
            rt::ActionSpec spec{id, "Preview timer", {}};
            spec.policy = {{slot}, priority, true, false, false, duration};
            spec.create = [duration] { return std::make_unique<Timer>(duration); };
            registry.RegisterAction(std::move(spec));
            required.push_back(id);
        };
        add("Preview.Cast", "UpperBody", 4, 0);
        add("Preview.Slash", "UpperBody", 2, 1);
        add("Preview.Stride", "Movement", 4, 0);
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
            if (enabled && ImGui::SmallButton(("Cancel##" + run.id).c_str()))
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
                                   it->status == rt::ActionStatus::Cancelled ? it->reason.c_str() : "");
            }
            ImGui::TreePop();
        }
    }
};
}
