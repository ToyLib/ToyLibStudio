#pragma once
#include "KitScript/LuaEngine.h"
#include "Project.h"
#include "LuaAssist.h"
#include "GearUI/LuaEditor.h"
#include "GearUI/LuaEditing.h"
#include "GearUI/Text.h"

namespace character_designer {
using toy::kit::gear::Tr;
using toy::kit::gear::Label;

class BehaviorLua
{
    toy::kit::gear::LuaEditor editor{toy::kit::LuaEngine::CheckSyntax};
    ActionUsage mUsage;

public:
    void Open(const std::string& text)
    {
        editor.Open(text);
        mUsage = ScanActions(text, editor.Source());
    }

    const ActionUsage& Assist(std::string& text, const rt::CharacterRegistry& registry)
    {
        if (ImGui::BeginCombo(Label("Insert hook"), Tr("Choose callback")))
        {
            const auto pos = text.rfind("return ");
            const auto name = pos == text.npos ? "" : text.substr(pos + 7, text.find_first_of(" \t\r\n",pos+7) - pos - 7);
            for (std::string hook : {"onEnter","onExit","onSuspend","onResume","onTick","onInput"})
            {
                auto signature = name + ":" + hook;
                ImGui::BeginDisabled(name.empty() || text.find(signature) != text.npos);
                if (ImGui::Selectable(hook.c_str()))
                {
                    std::string args = hook == "onTick" ? ", dt" : hook == "onInput" ? ", input" : "";
                    text.insert(pos, "function " + signature + "(ctx" + args + ")\n    \nend\n\n");
                    Open(text);
                }
                ImGui::EndDisabled();
            }
            ImGui::EndCombo();
        }
        auto& usage = mUsage;
        for (const auto& lit : usage.literals)
        {
            const auto value = text.substr(lit.begin, lit.end - lit.begin);
            if (lit.closed && !registry.actions.contains(value))
            {
                ImGui::PushID(int(lit.begin));
                if (ImGui::SmallButton(("Unknown Action  L" + std::to_string(lit.line) + "  " + value).c_str()))
                {
                    editor.Jump(lit.line);
                }
                ImGui::PopID();
            }
        }
        return usage;
    }

    // Context signatures come from the same annotations as CharacterAPI.
    static const auto& Methods()
    {
        static const auto methods = [] {
            std::vector<std::string> result;
            auto api = rt::CharacterRegistry{}.LuaAnnotations();
            constexpr std::string_view marker = "function Context:";
            for (size_t p = 0; (p = api.find(marker,p)) != api.npos;)
            {
                p += marker.size();
                auto end = api.find(')',p);
                if (end == api.npos) break;
                result.push_back(api.substr(p,end-p+1));
            }
            return result;
        }();
        return methods;
    }

    toy::kit::gear::LuaCandidates Candidates(std::string_view text, size_t pos,
            const rt::CharacterRegistry& registry, const CharacterDesc& actor) const
    {
        using namespace toy::kit::gear;
        LuaCandidates list;
        for (auto lit : mUsage.literals)
        {
            if (pos < lit.begin || pos > lit.end) continue;
            auto prefix = text.substr(lit.begin,pos-lit.begin);
            for (auto& [id,spec] : registry.actions)
            {
                if (!id.starts_with(prefix) || (lit.closed && id == text.substr(lit.begin,lit.end-lit.begin))) continue;
                auto value = lit.Complete(text,spec);
                bool restricted = spec.playerOnly && actor.role != toy::kit::CharacterRole::Player;
                list.push_back({lit.begin,lit.end+lit.closed,value,value.size(),
                    id + std::string(ActionArguments(spec)),spec.description + (restricted ? Tr("  Player only") : "")});
            }
            return list;
        }
        auto start = LuaWordStart(text,pos);
        if (text.substr(0,start).ends_with("ctx:") && editing::Code(editor.Source(),text,pos))
            for (auto& signature : Methods())
                SuggestCall(list,text,start,pos,std::string_view(signature).substr(0,signature.find('(')),signature,"");
        return list;
    }

    bool ExitRequested() const { return editor.ExitRequested(); }

    void Draw(std::string& text, float height, const rt::CharacterRegistry& registry, const CharacterDesc& actor)
    {
        toy::kit::gear::LuaLanguage language;
        language.help = [](std::string_view code, size_t pos, std::string_view token) {
            if (code.substr(0,pos).ends_with("ctx:"))
                for (auto& signature : Methods())
                    if (std::string_view(signature).substr(0,signature.find('(')) == token) return "ctx:" + signature;
            return std::string{};
        };
        language.complete = [&](std::string_view code, size_t pos, const auto& source) {
            mUsage = ScanActions(code,source);
            return Candidates(code,pos,registry,actor);
        };
        if (editor.Draw(text, height, language))
            mUsage = ScanActions(text, editor.Source());
    }
};
}
