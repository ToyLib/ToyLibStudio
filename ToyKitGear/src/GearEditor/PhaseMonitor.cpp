#include "GearEditor/PhaseMonitor.h"
#include "GearUI/Theme.h"
#include "KitCore/Flow/GameFlow.h"
#include <imgui_stdlib.h>
#include <algorithm>
#include <sstream>

namespace toy::kit::gear
{
namespace
{
std::string Value(const EventValue& value)
{
    std::ostringstream out;
    std::visit([&](const auto& field)
    {
        out << std::boolalpha << field;
    }, value);
    return out.str();
}

std::string Outcome(const PhaseRecord& record)
{
    using Status = PhaseDecision::Status;
    const auto& decision = record.decision;
    switch (decision.status)
    {
    case Status::Disabled: return "ゲーム側で進行停止中";
    case Status::ChangingScene: return "シーン移動中";
    case Status::NoPhase: return "フェーズなし";
    case Status::PreviousPhase: return "前フェーズで発行";
    case Status::OutsideScope: return "配送範囲外";
    case Status::Evaluated: break;
    }
    if (decision.selected)
    {
        return "→ " + decision.state.routes.at(*decision.selected).route.next;
    }
    bool named{};
    bool objective{};
    bool unmet{};
    for (const auto& row : decision.state.routes)
    {
        named |= row.route.when.event == record.event.name;
        if (row.route.when.Matches(record.event))
        {
            if (!row.route.objective.empty())
            {
                objective = true;
            }
            else if (row.conditionsMet)
            {
                return "回数待ち";
            }
            else
            {
                unmet = true;
            }
        }
    }
    if (unmet)
    {
        return "条件未成立";
    }
    if (objective)
    {
        return "目標の達成待ち";
    }
    return named ? "フィルター不一致" : "対象遷移なし";
}

void DrawValues(const PhaseSnapshot& state, const EventRegistry& registry, const PhaseDecision* decision)
{
    ImGui::SeparatorText("進行キー");
    auto show = [&](const std::string& id, const std::string& label)
    {
        const auto it = state.values.find(id);
        std::string value = it == state.values.end() ? "未設定" : std::to_string(it->second);
        bool changed{};
        if (decision && it != state.values.end())
        {
            const auto old = decision->before.find(id);
            changed = old == decision->before.end() || old->second != it->second;
            if (changed)
            {
                value = (old == decision->before.end() ? "未設定" : std::to_string(old->second)) + " → " + value;
            }
        }
        ImGui::TextColored(changed ? theme::Accent() : ImGui::GetStyleColorVec4(ImGuiCol_Text),
                           "%s   %s", label.c_str(), value.c_str());
        if (id != label)
        {
            ImGui::TextDisabled("%s", id.c_str());
        }
    };
    for (const auto& [id, label] : registry.ProgressKeys())
    {
        show(id, label);
    }
    for (const auto& [id, value] : state.values)
    {
        if (!registry.ProgressKeys().contains(id))
        {
            show(id, id);
        }
    }
    if (registry.ProgressKeys().empty() && state.values.empty())
    {
        ImGui::TextDisabled("進行キーなし");
    }
    if (!state.objectives.empty())
    {
        ImGui::SeparatorText("Objective");
        for (const auto& [id, goal] : state.objectives)
        {
            ImGui::TextColored(goal.Complete() ? theme::Accent() : theme::Warning(),
                               "%s  %d / %d  %s", id.c_str(), goal.current, goal.required,
                               goal.Complete() ? "達成" : "未達成");
            if (goal.lost || goal.missingSeconds > 0)
            {
                ImGui::TextWrapped("生成 %d  消失 %d  待機 %.1f 秒", goal.spawned, goal.lost, goal.missingSeconds);
            }
        }
    }
}

void DrawRoutes(const PhaseSnapshot& state, const PhaseRecord* record)
{
    if (state.routes.empty())
    {
        ImGui::TextDisabled("このフェーズに遷移はありません");
    }
    for (size_t i = 0; i < state.routes.size(); ++i)
    {
        const auto& row = state.routes[i];
        const auto& route = row.route;
        const auto& when = route.when;
        const auto* event = record ? &record->event : nullptr;
        const bool named = event && event->name == when.event;
        const bool chosen = record && record->decision.selected == i;
        ImGui::Separator();
        ImGui::PushStyleColor(ImGuiCol_Text, chosen ? theme::Accent() : theme::Info());
        ImGui::TextWrapped("%zu  %s → %s", i + 1, when.event.c_str(), route.next.c_str());
        ImGui::PopStyleColor();
        if (chosen)
        {
            ImGui::TextColored(theme::Accent(), "この遷移を実行");
        }
        else if (record && record->decision.selected && i > *record->decision.selected)
        {
            ImGui::TextDisabled("先の遷移が成立したため未判定");
        }
        else if (event && !named)
        {
            ImGui::TextDisabled("別のイベントを待機");
        }
        for (const auto& [field, expected] : when.filter)
        {
            std::string detail = field + " = " + Value(expected);
            const bool failed = named && (!event->payload.contains(field) || event->payload.at(field) != expected);
            if (failed)
            {
                detail += "   受信 " + (event->payload.contains(field) ? Value(event->payload.at(field)) : "なし");
            }
            ImGui::PushStyleColor(ImGuiCol_Text, failed ? theme::Warning() : theme::Muted());
            ImGui::TextWrapped("%s", detail.c_str());
            ImGui::PopStyleColor();
        }
        if (!route.objective.empty())
        {
            ImGui::TextWrapped("目標 %s  （全目標の達成が必要）", route.objective.c_str());
        }
        else if (when.count > 1)
        {
            ImGui::Text("イベント回数  %d / %d", row.hits, when.count);
        }
        if (!route.conditions.empty())
        {
            ImGui::TextColored(row.conditionsMet ? theme::Accent() : theme::Warning(), "%s  %s",
                route.matchAny ? "OR" : "AND", row.conditionsMet ? "成立" : "未成立");
        }
        for (size_t j = 0; j < route.conditions.size(); ++j)
        {
            const auto& test = route.conditions[j];
            const auto actual = row.actual[j];
            const bool ok = actual && test.Matches(*actual);
            using Comparison = ProgressCondition::Comparison;
            constexpr std::array kOperators{"== ", "!= ", ">= ", "<= ", "オン", "オフ"};
            std::string expected = kOperators.at(static_cast<size_t>(test.comparison));
            std::string value = actual ? std::to_string(*actual) : "未設定";
            if (test.IsObjective())
            {
                expected = test.comparison == Comparison::Set ? "達成" : "未達成";
                value = actual.value_or(0) ? "達成" : "未達成";
            }
            else if (test.comparison < Comparison::Set)
            {
                expected += std::to_string(test.value);
            }
            ImGui::PushStyleColor(ImGuiCol_Text, ok ? theme::Accent() : theme::Warning());
            ImGui::TextWrapped("%s  %s%s  %s  （実際 %s）", ok ? "OK" : "NG",
                test.IsObjective() ? "Objective / " : "", test.key.c_str(), expected.c_str(), value.c_str());
            ImGui::PopStyleColor();
        }
    }
}
}

void PhaseMonitor::Draw(PhaseHistory& history, const EventRegistry& registry, GameFlow* flow)
{
    const auto& records = history.Records();
    auto* scene = flow ? flow->CurrentScene() : nullptr;
    ImGui::TextColored(theme::Accent(), "%s", flow ? "LIVE  /  Phase Designer" : "Phase Designer  /  前回の実行");
    if (scene)
    {
        ImGui::SameLine();
        ImGui::Text("%s / %s", scene->GetSceneID(), scene->Phases().Current().c_str());
    }
    ImGui::SameLine();
    if (ImGui::Button("最新を追跡"))
    {
        mPinned.reset();
    }
    if (flow)
    {
        ImGui::SameLine();
        if (ImGui::Button("履歴をクリア"))
        {
            history.Clear();
            mPinned.reset();
        }
    }
    ImGui::Separator();
    const float width = ImGui::GetContentRegionAvail().x;
    const PhaseRecord* selected = mPinned ? &*mPinned : nullptr;
    ImGui::BeginChild("History", {width * .32f, 0}, true);
    ImGui::SeparatorText("イベント履歴  /  新しい順");
    ImGui::TextDisabled("%zu / %zu 件   選択で詳細を固定", records.size(), PhaseHistory::kCapacity);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##search", "イベント名・シーン・フェーズ", &mSearch);
    ImGui::Checkbox("遷移候補・値の変化のみ", &mRelevantOnly);
    ImGui::BeginChild("Records");
    for (auto it = records.rbegin(); it != records.rend(); ++it)
    {
        const auto& row = *it;
        const auto& state = row.decision.state;
        if (!mSearch.empty() && row.event.name.find(mSearch) == std::string::npos &&
            row.scene.find(mSearch) == std::string::npos && state.phase.find(mSearch) == std::string::npos)
        {
            continue;
        }
        if (mRelevantOnly && !row.decision.selected && row.decision.before == state.values &&
            std::ranges::none_of(state.routes, [&](const auto& item)
            {
                return item.route.when.event == row.event.name;
            }))
        {
            continue;
        }
        if (!selected)
        {
            selected = &row;
        }
        const auto label = "#" + std::to_string(row.number) + "  " + row.event.name;
        if (ImGui::Selectable(label.c_str(), selected->number == row.number))
        {
            mPinned = row;
            selected = &*mPinned;
        }
        ImGui::TextWrapped("%s / %s   %s", row.scene.c_str(), state.phase.c_str(), Outcome(row).c_str());
        ImGui::Separator();
    }
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("Decision", {flow ? width * .39f : 0.f, 0}, true);
    if (selected)
    {
        const auto& record = *selected;
        ImGui::TextDisabled("%s  #%llu   +%.3f s", mPinned ? "固定中" : "最新",
            static_cast<unsigned long long>(record.number), record.seconds);
        ImGui::TextWrapped("%s / %s", record.scene.c_str(), record.decision.state.phase.c_str());
        ImGui::TextWrapped("%s   [%s]", record.event.name.c_str(), ToString(record.event.scope));
        ImGui::TextColored(record.decision.selected ? theme::Accent() : theme::Warning(), "%s", Outcome(record).c_str());
        const auto& source = record.event.source;
        if (source.instanceId || !source.definitionId.empty() || !source.placementId.empty())
        {
            ImGui::TextWrapped("発行元  %s  %s  #%llu", source.definitionId.c_str(), source.placementId.c_str(),
                               static_cast<unsigned long long>(source.instanceId));
        }
        for (const auto& [name, value] : record.event.payload)
        {
            ImGui::TextWrapped("%s = %s", name.c_str(), Value(value).c_str());
        }
        DrawValues(record.decision.state, registry, &record.decision);
        ImGui::SeparatorText("判定時の遷移条件");
        DrawRoutes(record.decision.state, &record);
    }
    else
    {
        ImGui::TextDisabled("該当するイベントがありません");
    }
    ImGui::EndChild();
    if (flow)
    {
        ImGui::SameLine();
        ImGui::BeginChild("Current", {}, true);
        ImGui::TextColored(theme::Accent(), "現在の状態");
        if (scene)
        {
            const auto state = scene->Phases().Inspect();
            DrawValues(state, registry, nullptr);
            ImGui::SeparatorText("次の遷移条件");
            DrawRoutes(state, nullptr);
        }
        else
        {
            ImGui::TextDisabled("シーン読み込み中");
        }
        ImGui::EndChild();
    }
}
}
