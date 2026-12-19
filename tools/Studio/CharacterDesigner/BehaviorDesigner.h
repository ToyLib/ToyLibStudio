#pragma once
#include "Project.h"
#include "StateGraphView.h"
#include "LuaEditor.h"
#include "KitScript/LuaBehavior.h"
#include <algorithm>

namespace character_designer {

// The character and the definition have independent save boundaries. The test
// character is only a viewport choice and never enters the definition JSON.
class BehaviorDesigner
{
    rt::StateGraph draft;
    std::string saved, newID, stateID, testID, message;
    std::string script, source, original;
    LuaEditor editor;
    int selected = 0;
    std::string luaName, filter;
    std::vector<std::string> required;
    toy::kit::character::BehaviorArgs newDefaults;
    std::string parameterName;
    float parameterValue = 0;

    bool LuaDirty() const { return original != source; }
    bool Changed() const { return !saved.empty() && rt::DefinitionJson(draft) != saved; }

    static void Choose(const char* label, std::string& value, const auto& items)
    {
        if (!ImGui::BeginCombo(label, value.c_str())) return;
        for (const auto& id : items)
            if (ImGui::Selectable(id.c_str(), value == id)) value = id;
        ImGui::EndCombo();
    }

    bool graphView = true;
    std::string fromNode, linkCondition;
    void Graph(const rt::CharacterRegistry& registry)
    {
        int clicked = DrawGraph(draft, draft.states[selected].id);
        if (clicked >= 0)
        {
            selected = clicked;
            stateID = draft.states[selected].id;
        }
        if (registry.conditions.empty() || draft.states.size() < 2) return;
        if (fromNode.empty())
        {
            if (ImGui::Button("Connect from selected")) fromNode = draft.states[selected].id;
            return;
        }
        std::vector<std::string> conditions;
        for (const auto& [id, fn] : registry.conditions) conditions.push_back(id);
        if (!registry.conditions.contains(linkCondition)) linkCondition = conditions.front();
        ImGui::TextWrapped("%s からの遷移先ノードを選択", fromNode.c_str());
        Choose("Condition", linkCondition, conditions);
        ImGui::BeginDisabled(fromNode == draft.states[selected].id);
        if (ImGui::Button("Connect"))
        {
            if (ConnectStates(draft, fromNode, draft.states[selected].id, linkCondition)) fromNode.clear();
            else message = "同じ条件の遷移があります。Transitions で確認してください。";
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel link")) fromNode.clear();
    }

    void States(const rt::CharacterRegistry& registry)
    {
        std::vector<std::string> ids, names;
        for (auto& s : draft.states) ids.push_back(s.id);
        for (const auto& [id, spec] : registry.behaviors) names.push_back(id);
        Choose("Initial", draft.initial, ids);
        if (ImGui::Checkbox("Graph view", &graphView)) fromNode.clear();
        if (graphView) Graph(registry);
        else for (int i = 0; i < int(ids.size()); ++i)
        {
            auto& s = draft.states[i];
            if (ImGui::Selectable((s.id + "    /    " + s.behavior).c_str(), i == selected))
            {
                selected = i;
                stateID = s.id;
            }
        }
        ImGui::BeginDisabled(!fromNode.empty());
        ImGui::InputText("State ID", &stateID);
        ImGui::BeginDisabled(!ValidId(stateID) || std::ranges::find(ids, stateID) != ids.end());
        if (ImGui::Button("Add state"))
        {
            selected = int(draft.states.size());
            draft.states.push_back({stateID, "ToyKit.Idle", {}, {}});
        }
        ImGui::SameLine();
        if (ImGui::Button("Rename"))
        {
            auto& id = draft.states[selected].id;
            if (draft.initial == id) draft.initial = stateID;
            for (auto& link : draft.transitions)
            {
                if (link.from == id) link.from = stateID;
                if (link.to == id) link.to = stateID;
            }
            id = stateID;
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        const auto id = draft.states[selected].id;
        const bool referenced = id == draft.initial || std::ranges::any_of(draft.transitions,
            [&](const auto& r) { return r.from == id || r.to == id; });
        ImGui::BeginDisabled(referenced);
        if (ImGui::Button("Delete"))
        {
            draft.states.erase(draft.states.begin() + selected);
            selected = 0;
            stateID = draft.states.front().id;
        }
        ImGui::EndDisabled();
        if (referenced) ImGui::TextDisabled("削除するには初期状態と遷移の参照を外してください。");
        ImGui::EndDisabled();
        auto& s = draft.states[selected];
        ImGui::SeparatorText(s.id.c_str());
        auto before = s.behavior;
        Choose("Behavior", s.behavior, names);
        if (before != s.behavior)
        {
            s.parameters.clear();
            s.implementation = "C++";
        }
        if (auto it = registry.behaviors.find(s.behavior); it != registry.behaviors.end())
        {
            const auto& spec = it->second;
            std::vector<std::string> implementations;
            if (spec.create || spec.catalogOnly) implementations.push_back("C++");
            if (!spec.script.empty()) implementations.push_back("Lua");
            if (before != s.behavior && !implementations.empty()) s.implementation = implementations.front();
            Choose("Implementation", s.implementation, implementations);
            for (const auto& a : it->second.requiredActions) ImGui::BulletText("%s", a.c_str());
            for (const auto& [key, initial] : it->second.defaults)
            {
                float v = s.parameters.contains(key) ? s.parameters.at(key) : initial;
                if (ImGui::DragFloat(key.c_str(), &v, .01f, 0.f, 100.f)) s.parameters[key] = v;
            }
            if (!it->second.script.empty()) ImGui::Text("Lua   %s", it->second.script.c_str());
        }
    }

    void NewLua(const Project& project, const rt::CharacterRegistry& registry)
    {
        if (!ImGui::CollapsingHeader("New Lua Behavior")) return;
        ImGui::InputText("Name", &luaName);
        ImGui::TextUnformatted("Required Actions");
        for (const auto& [id, action] : registry.actions)
        {
            bool value = std::ranges::find(required, id) != required.end();
            if (ImGui::Checkbox(id.c_str(), &value))
            {
                if (value) required.push_back(id);
                else std::erase(required, id);
            }
        }
        if (ImGui::TreeNode("Parameter defaults"))
        {
            ImGui::InputText("Parameter", &parameterName);
            ImGui::DragFloat("Default", &parameterValue, .05f, 0.f, 100.f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::BeginDisabled(!ValidId(parameterName) || !std::isfinite(parameterValue) || parameterValue < 0);
            if (ImGui::Button("Add / update")) newDefaults[parameterName] = parameterValue;
            ImGui::EndDisabled();
            for (auto it = newDefaults.begin(); it != newDefaults.end();)
            {
                ImGui::PushID(it->first.c_str());
                ImGui::Text("%s   %.2f", it->first.c_str(), it->second);
                ImGui::SameLine();
                if (ImGui::SmallButton("Remove")) it = newDefaults.erase(it);
                else ++it;
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
        const auto id = project.game.filename().string() + "." + luaName;
        ImGui::BeginDisabled(!ValidId(luaName) || registry.behaviors.contains(id) || LuaDirty());
        if (ImGui::Button("Create and assign to selected state"))
        {
            CreateLuaBehavior(project, luaName, required, newDefaults);
            auto& row = draft.states[selected];
            row.behavior = id;
            row.implementation = "Lua";
            row.parameters.clear();
            message = "Created " + id + " / Save State Graph で割り当てを保存";
            newDefaults.clear();
            parameterName.clear();
            required.clear();
            luaName.clear();
        }
        ImGui::EndDisabled();
    }

    void Reference(const rt::CharacterRegistry& registry, const CharacterData& actor)
    {
        if (ImGui::SmallButton("API Reference")) ImGui::OpenPopup("State API");
        if (!ImGui::BeginPopup("State API")) return;
        ImGui::TextUnformatted("onEnter / onSuspend / onResume / onExit (ctx)");
        ImGui::TextUnformatted("onInput(ctx, input)   onTick(ctx, dt)   input:pressed(button)");
        ImGui::TextUnformatted("ctx:elapsed()   ctx:param(key)   ctx:actions()   ctx:describe(id)");
        ImGui::TextUnformatted("ctx:distance()   ctx:canSee()   ctx:offsetDistance([x, z])   ctx:trait(key)");
        if (ImGui::TreeNode("Character traits"))
        {
            ImGui::TextUnformatted("hasPatrol (0/1)   healthRatio, meleeReach (Enemy / Companion)");
            ImGui::TextUnformatted("Companion: leaderDistance (-1 if absent), companion.followDistance, companion.stopDistance");
            for (auto& p : toy::kit::character::FleeParameters) ImGui::BulletText("flee.%s", p.key);
            for (auto& p : toy::kit::character::CombatParameters) ImGui::BulletText("combat.%s (Enemy)", p.key);
            ImGui::TreePop();
        }
        ImGui::TextUnformatted("ctx:request(id [, input]) -> result, handle (継続時のみ)");
        ImGui::TextUnformatted("ctx:status(handle) -> status, elapsed, reason   ctx:cancel(handle) -> bool");
        ImGui::InputText("Search", &filter);
        auto current = registry.behaviors.find(draft.states[selected].behavior);
        for (const auto& [id, action] : registry.actions)
        {
            if (id.find(filter) == std::string::npos && action.description.find(filter) == std::string::npos) continue;
            const bool equipped = std::ranges::find(actor.actions, id) != actor.actions.end();
            const bool declared = current != registry.behaviors.end() &&
                std::ranges::find(current->second.requiredActions, id) != current->second.requiredActions.end();
            ImGui::PushID(id.c_str());
            ImGui::SeparatorText(id.c_str());
            ImGui::Text("%s   %s   %s", action.description.c_str(), equipped ? "装備済" : "未装備",
                        declared ? "宣言済" : "未宣言");
            ImGui::TextDisabled("%s   Priority %d", action.Ongoing() ? "Ongoing" : "Instant", action.policy.priority);
            for (const auto& channel : action.policy.channels) ImGui::BulletText("%s", channel.c_str());
            if (action.Ongoing())
                ImGui::TextWrapped("%s / %s / %s", action.policy.interruptible ? "中断可" : "中断不可",
                    action.policy.resumeOnPop ? "Pop で再開" : "Push で終了",
                    action.policy.cancelOnDamage ? "被弾で中止" : "被弾時も継続");
            if (!action.service.empty()) ImGui::TextDisabled("Requires %s", action.service.c_str());
            std::string code = "ctx:request(\"" + id + "\"" + (action.requiresInput ? ", input)" : action.walkOffset ? ", {x=2, z=0, speed=2})" : ")");
            if (ImGui::SmallButton("Copy")) ImGui::SetClipboardText(code.c_str());
            ImGui::SameLine();
            ImGui::TextUnformatted(code.c_str());
            ImGui::PopID();
        }
        ImGui::EndPopup();
    }

    void Rules(const rt::CharacterRegistry& registry)
    {
        std::vector<std::string> ids, conditions;
        for (const auto& s : draft.states) ids.push_back(s.id);
        auto sources = ids;
        sources.push_back("*");
        for (const auto& [id, fn] : registry.conditions) conditions.push_back(id);
        ImGui::TextWrapped("Agent の自動遷移。Reset を優先し、同じ優先度では上から最初に成立した規則を使います。");
        ImGui::BeginDisabled(conditions.empty());
        if (ImGui::Button("Add transition"))
            draft.transitions.push_back({draft.states[selected].id, ids[(selected+1)%ids.size()], conditions.front()});
        ImGui::EndDisabled();
        for (int i = 0; i < int(draft.transitions.size()); ++i)
        {
            auto& r = draft.transitions[i];
            ImGui::PushID(i);
            ImGui::Separator();
            ImGui::Text("#%d", i+1);
            ImGui::SameLine();
            bool remove = ImGui::SmallButton("Delete");
            ImGui::SameLine();
            bool up = ImGui::SmallButton("Up");
            Choose("From", r.from, sources);
            Choose("Condition", r.condition, conditions);
            int op = int(r.operation);
            if (ImGui::Combo("Operation", &op, "Change\0Push\0Pop\0Reset\0"))
            {
                r.operation = rt::Operation(op);
                if (r.operation == rt::Operation::Pop) r.to.clear();
                else if (r.to.empty()) r.to = ids.front();
            }
            if (r.operation != rt::Operation::Pop) Choose("To", r.to, ids);
            ImGui::PopID();
            if (remove) { draft.transitions.erase(draft.transitions.begin()+i); break; }
            if (up && i) std::swap(r, draft.transitions[i-1]);
        }
    }

    void Code(const Project& project, const rt::CharacterRegistry& registry, const CharacterData& character)
    {
        const auto& state = draft.states[selected];
        auto it = registry.behaviors.find(state.behavior);
        if (it != registry.behaviors.end() && it->second.preset && !LuaDirty())
        {
            ImGui::TextWrapped("ToyKit preset (read only): %s", it->second.script.c_str());
            return;
        }
        const auto path = state.implementation != "Lua" || it == registry.behaviors.end() ? std::string{} : it->second.script;
        if (!LuaDirty() && path != script)
        {
            source = original = path.empty() ? "" : ReadScript(project.game / "Assets", path);
            script = path;
            editor.Open(source);
        }
        if (script.empty()) { ImGui::TextWrapped("States で Lua を使う行動を選んでください。"); return; }
        ImGui::TextWrapped("%s%s", script.c_str(), LuaDirty() ? " *" : "");
        if (script != path) ImGui::TextWrapped("前の状態の未保存ファイルを表示しています。保存か破棄で切り替わります。");
        ImGui::TextWrapped("Lua の保存は同じスクリプトを使う全定義に反映されます。");
        if (ImGui::Button("Save Lua") && LuaDirty())
        {
            auto error = toy::kit::LuaEngine::CheckSyntax(source);
            if (!error.empty()) throw std::runtime_error(error);
            SaveScript(project.game / "Assets", script, source, &original);
            original = source;
            message = "Saved " + script;
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard / Reload Lua"))
        {
            source = original = ReadScript(project.game / "Assets", script);
            editor.Open(source);
        }
        if (script == path) editor.Assist(source, registry, state.behavior, character);
        editor.Draw(source, std::max(160.f, ImGui::GetContentRegionAvail().y - 48.f));
    }

public:
    bool Dirty() const { return LuaDirty() || Changed(); }
    void Open(const rt::StateGraph& d)
    {
        draft = d;
        saved = rt::DefinitionJson(d);
        selected = 0;
        stateID = d.states.front().id;
        fromNode.clear();
        newID.clear();
        required.clear();
        luaName.clear();
        filter.clear();
        parameterName.clear();
        newDefaults.clear();
        testID.clear();
        message.clear();
        source.clear();
        original.clear();
        script.clear();
    }
    void PreviewCode(const Project& project, const CharacterData& character)
    {
        if (!ImGui::CollapsingHeader("Edit Lua / selected state")) return;
        if (!message.empty()) ImGui::TextWrapped("%s", message.c_str());
        try { Code(project, rt::CharacterRegistry::ForProject(project.game, character), character); }
        catch (const std::exception& e) { message = e.what(); }
    }

    void Draw(const Project& project, BehaviorIndex& index, CharacterData& character,
              bool& visible, auto&& preview)
    {
        ImGui::SeparatorText("Behavior Designer   /   State Graph");
        if (ImGui::Button("Back to Character")) visible = false;
        ImGui::SameLine();
        ImGui::Text("%s%s", draft.id.c_str(), Dirty() ? " *" : "");
        std::string users = "参照元（保存済み）";
        for (const auto& id : index.users[draft.id]) users += "  " + id;
        ImGui::TextWrapped("%s", users.c_str());
        ImGui::TextWrapped("Save State Graph は共有先にも反映。Duplicate は編集する個体だけに割り当てます。");
        if (ImGui::Button("Save State Graph"))
        {
            const auto file = project.game / "Studio/StateGraphs" / (draft.id + ".json");
            if (rt::DefinitionJson(rt::ReadDefinition(file)) != saved)
                throw std::runtime_error("外部変更があります。再読込してください。");
            index.Validate(project, character, draft);
            index.Save(project, draft, true);
            saved = rt::DefinitionJson(draft);
            message = "Saved " + draft.id;
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard / Reload"))
        {
            if (Dirty()) ImGui::OpenPopup("Discard changes?");
            else Open(rt::ReadDefinition(project.game / "Studio/StateGraphs" / (draft.id + ".json")));
        }
        if (ImGui::BeginPopupModal("Discard changes?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("行動定義と Lua の未保存変更を破棄しますか？");
            bool discard = ImGui::Button("Discard");
            ImGui::SameLine();
            if (ImGui::Button("Cancel") || discard) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            if (discard) Open(rt::ReadDefinition(project.game / "Studio/StateGraphs" / (draft.id + ".json")));
        }
        ImGui::InputText("New ID", &newID);
        ImGui::BeginDisabled(!ValidId(newID) || index.definitions.contains(newID) || LuaDirty());
        bool duplicate = ImGui::Button("Duplicate & assign");
        ImGui::EndDisabled();
        if (duplicate)
        {
            auto copy = draft;
            copy.id = newID;
            auto c = character;
            c.stateGraph = newID;
            index.Validate(project, c, copy);
            index.Save(project, copy, false);
            character.stateGraph = copy.id;
            Open(copy);
            message = "複製しました。Character の Save で割り当てを保存してください。";
        }
        if (!message.empty()) ImGui::TextWrapped("%s", message.c_str());
        const auto registry = rt::CharacterRegistry::ForProject(project.game, character);
        std::vector<std::string> ids{"Current"};
        for (const auto& [id,c] : index.characters) ids.push_back(id);
        if (testID.empty()) testID = "Current";
        Choose("Test as", testID, ids);
        if (!registry.catalogStatus.empty()) ImGui::TextWrapped("%s", registry.catalogStatus.c_str());
        ImGui::BeginDisabled(LuaDirty() || registry.offline);
        bool test = ImGui::Button("Test draft");
        ImGui::EndDisabled();
        if (test)
        {
            auto c = testID == "Current" ? character : index.characters.at(testID);
            c.stateGraph = draft.id;
            preview(c, draft);
        }
        ImGui::SameLine();
        Reference(registry, character);
        try { index.Validate(project, character, draft); }
        catch (const std::exception& e) { ImGui::TextWrapped("%s", e.what()); }
        if (ImGui::BeginTabBar("Definition"))
        {
            if (ImGui::BeginTabItem("States")) { States(registry); NewLua(project, registry); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Transitions")) { Rules(registry); ImGui::EndTabItem(); }
            if (ImGui::BeginTabItem("Lua"))
            {
                try { Code(project, registry, character); } catch (const std::exception& e) { message = e.what(); }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }
};
} // namespace character_designer
