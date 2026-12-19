#pragma once

#include "Engine/Core/Application.h"
#include "KitCharacter/CharacterFactory.h"
#include "KitScript/LuaBehavior.h"
#include <algorithm>
#include <imgui.h>

namespace character_designer {

// Agent が所有する状態と Lua をテストの間だけ参照する。
class PreviewPlayback
{
public:
    toy::SimulationMode Mode() const { return mMode; }
    void SetPaused(bool paused) { mMode = paused ? toy::SimulationMode::Paused : toy::SimulationMode::Running; }
    void Step() { if (mMode == toy::SimulationMode::Paused) mMode = toy::SimulationMode::Step; }
    void ReloadState(const toy::kit::character::BehaviorStateData& state, bool fileChanged);

protected:
    ~PreviewPlayback() = default;
    void BindStates(toy::kit::AgentStates& states, const toy::kit::character::CharacterData& data)
    {
        mMachine = &states;
        for (const auto& state : data.behavior.machine->states)
            mStates.push_back({state.id, state.behavior, state.script,
                dynamic_cast<toy::kit::LuaBehavior*>(states.FindBehavior(state.id))});
    }
    bool Advance(float& dt, toy::kit::LuaBehavior* script = nullptr)
    {
        if (mAutoReload && (mPollTime += dt) >= .5f)
        {
            mPollTime = 0;
            if (!mMachine && script && script->PreviewChanged()) script->ReloadNPC();
            for (const auto& item : mStates)
                if (item.lua && item.lua->PreviewChanged()) item.lua->ReloadNPC();
        }
        if (mMode == toy::SimulationMode::Paused) return false;
        if (mMode == toy::SimulationMode::Step)
        {
            dt = toy::SimulationStepSeconds;
            SetPaused(true);
        }
        return true;
    }
    void DrawPlayback(toy::kit::LuaBehavior* script);
    void DrawState() const;
    void DrawLua(toy::kit::LuaBehavior* script);
    toy::kit::AgentStates* mMachine = nullptr;

    struct PreviewState
    {
        std::string id, behavior, file;
        toy::kit::LuaBehavior* lua;
    };
    std::vector<PreviewState> mStates;
private:
    toy::SimulationMode mMode = toy::SimulationMode::Running;
    bool mFollowLog = true;
    bool mAutoReload = true;
    float mPollTime = 0;
};

inline void PreviewPlayback::ReloadState(const toy::kit::character::BehaviorStateData& state, bool fileChanged)
{
    for (const auto& item : mStates)
    {
        if (!item.lua) continue;
        if (item.id == state.id) item.lua->SetParameters(state.parameters);
        else if (!fileChanged || item.file != state.script) continue;
        item.lua->ReloadNPC();
    }
}

inline void PreviewPlayback::DrawPlayback(toy::kit::LuaBehavior* script)
{
    const bool paused = mMode != toy::SimulationMode::Running;
    if (mMachine)
    {
        auto& states = *mMachine;
        if (ImGui::BeginCombo("Force state", std::string(states.Current()).c_str()))
        {
            for (const auto& item : mStates)
                if (ImGui::Selectable(item.id.c_str(), states.Current() == item.id))
                    states.ForceState(item.id);
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("次の更新または Step で切り替えます。必須条件が優先されます。");
    }
    if (ImGui::Button(paused ? "Resume" : "Pause")) SetPaused(!paused);
    ImGui::SameLine();
    ImGui::BeginDisabled(!paused || (!mMachine && script && !script->IsReady()));
    if (ImGui::Button("Step")) Step();
    ImGui::SetItemTooltip("入力・行動・物理を 1/60 秒分だけ進めます。");
    ImGui::EndDisabled();
    if (!script && std::ranges::none_of(mStates, [](const auto& item) { return item.lua; })) return;
    if (ImGui::Button(mMachine ? "Reload all Lua" : "Reload Lua"))
    {
        if (!mMachine && script) script->ReloadNPC();
        for (const auto& item : mStates)
            if (item.lua) item.lua->ReloadNPC();
    }
    ImGui::SetItemTooltip("位置と遷移履歴を保ち、self を初期化します。待機中の状態は次の入場時に読み直します。");
    ImGui::SameLine();
    ImGui::Checkbox("Auto reload", &mAutoReload);
    ImGui::SetItemTooltip("停止中も Lua と require 先を約 0.5 秒ごとに確認します。");
    if (!script) return;
    if (!script->IsReady() || !script->ReloadError().empty())
    {
        ImGui::TextColored({1, .55f, .3f, 1}, "%s", script->IsReady()
            ? "再読込失敗：直前の Lua を使用中" : "Lua 停止中");
        const auto& message = script->IsReady() ? script->ReloadError() : script->LastError();
        ImGui::TextWrapped("%s", message.c_str());
    }
}

inline void PreviewPlayback::DrawState() const
{
    if (!mMachine) return;
    const auto* states = mMachine;
    const auto current = states->Current();
    ImGui::Text("State   %.*s", static_cast<int>(current.size()), current.data());
    const auto& history = states->History();
    ImGui::Text("Previous   %s    Time   %.3f s", history.empty() ? "-" : history.back().from.c_str(),
                states->Elapsed());
    const auto pending = states->Pending();
    ImGui::Text("Pending   %s", pending.empty() ? "-" : std::string(pending).c_str());
    for (const auto& item : mStates)
        if (item.id == current) ImGui::TextWrapped("Behavior   %s", item.behavior.c_str());
    if (!history.empty()) ImGui::TextWrapped("Reason   %s", history.back().reason.c_str());
    if (ImGui::CollapsingHeader("Transition history"))
    {
        if (history.empty()) ImGui::TextDisabled("No transitions");
        for (auto it = history.rbegin(); it != history.rend(); ++it)
            ImGui::TextWrapped("%s -> %s  (%.3f s)  %s", it->from.c_str(), it->to.c_str(),
                               it->elapsed, it->reason.c_str());
    }
    const auto error = states->TransitionError();
    if (!error.empty()) ImGui::TextWrapped("%.*s", static_cast<int>(error.size()), error.data());
}

inline void PreviewPlayback::DrawLua(toy::kit::LuaBehavior* script)
{
    if (!script) return;
    if (ImGui::CollapsingHeader("Lua self", ImGuiTreeNodeFlags_DefaultOpen))
    {
        for (const auto& [name, value] : script->InspectSelf())
            ImGui::TextWrapped("%s = %s", name.c_str(), value.c_str());
    }
    auto* log = script->PreviewLog();
    if (!log) return;
    ImGui::SeparatorText("Lua log");
    if (ImGui::SmallButton("Clear")) log->Clear();
    ImGui::SameLine();
    if (ImGui::SmallButton("Copy"))
    {
        std::string text;
        for (const auto& line : log->Lines()) text += line + '\n';
        ImGui::SetClipboardText(text.c_str());
    }
    ImGui::SameLine();
    ImGui::Checkbox("Auto-scroll", &mFollowLog);
    if (ImGui::BeginChild("##LuaLog", {0, ImGui::GetTextLineHeightWithSpacing() * 8}, ImGuiChildFlags_Borders))
    {
        if (log->Lines().empty()) ImGui::TextDisabled("print() の出力がここに表示されます。");
        for (const auto& line : log->Lines()) ImGui::TextWrapped("%s", line.c_str());
        if (mFollowLog && !log->Lines().empty()) ImGui::SetScrollHereY(1.f);
    }
    ImGui::EndChild();
}

} // namespace character_designer
