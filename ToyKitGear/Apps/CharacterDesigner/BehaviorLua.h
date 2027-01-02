#pragma once
#include "KitScript/LuaEngine.h"
#include "KitCharacter/Behavior/BehaviorContextAPI.h"
#include "Project.h"
#include "LuaAssist.h"
#include "GearUI/LuaEditor.h"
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

    const ActionUsage& Assist(const std::string& text, const rt::CharacterRegistry& registry)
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
                    editor.Insert(pos, "function " + signature + "(ctx" + args + ")\n    \nend\n\n");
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
                if (ImGui::SmallButton((Tr("Unknown Action  L") + std::to_string(lit.line) + "  " + value).c_str()))
                {
                    editor.Jump(lit.line);
                }
                ImGui::PopID();
            }
        }
        return usage;
    }

    toy::kit::gear::LuaCandidates Candidates(std::string_view text, size_t pos,
            const rt::CharacterRegistry& registry, const CharacterDesc& actor) const
    {
        using namespace toy::kit::gear;
        LuaCandidates list;
        for (auto lit : mUsage.literals)
        {
            if (pos < lit.begin || pos > lit.end)
            {
                continue;
            }
            auto prefix = text.substr(lit.begin,pos-lit.begin);
            for (auto& [id,spec] : registry.actions)
            {
                if (!id.starts_with(prefix) || (lit.closed && id == text.substr(lit.begin,lit.end-lit.begin)))
                {
                    continue;
                }
                auto value = CompleteAction(lit, text,spec);
                bool restricted = spec.playerOnly && actor.role != toy::kit::CharacterRole::Player;
                list.push_back({lit.begin,lit.end+lit.closed,value,value.size(),
                    id + std::string(ActionArguments(spec)), spec.preset + " / " + spec.description + (restricted ? Tr("  Player only") : "")});
            }
            return list;
        }
        auto start = LuaWordStart(text,pos);
        if (mUsage.ContextMethod(text,start))
        {
            for (const auto& method : rt::BehaviorContextMethods())
            {
                SuggestCall(list,text,start,pos,method.name,method.Signature(),"");
            }
        }
        return list;
    }

    bool ExitRequested() const { return editor.ExitRequested(); }

    void Draw(std::string& text, float height, const rt::CharacterRegistry& registry, const CharacterDesc& actor)
    {
        toy::kit::gear::LuaLanguage language;
        language.help = [this](std::string_view code, size_t pos, std::string_view token) {
            if (mUsage.ContextMethod(code,pos))
            {
                for (const auto& method : rt::BehaviorContextMethods())
                {
                    if (token == method.name)
                    {
                        return "ctx:" + method.Signature();
                    }
                }
            }
            return std::string{};
        };
        language.changed = [&](std::string_view code, const auto& source) {
            mUsage = ScanActions(code,source);
        };
        language.revision = [&] {
            const size_t cursor = editor.Cursor();
            if (cursor <= text.size() && mUsage.ContextMethod(text,toy::kit::gear::LuaWordStart(text,cursor)))
            {
                return size_t{0};
            }
            size_t version = static_cast<size_t>(actor.role);
            auto combine = [&](size_t part) {
                version ^= part + 0x9e3779b9 + (version<<6) + (version>>2);
            };
            combine(static_cast<size_t>(toy::kit::gear::GetLanguage()));
            for (const auto& [id,spec] : registry.actions)
            {
                combine(std::hash<std::string>{}(id));
                combine(std::hash<std::string>{}(spec.description));
                combine(std::hash<std::string>{}(spec.preset));
                combine(static_cast<size_t>(spec.argument));
                combine(spec.playerOnly);
                combine(spec.requiresInput);
                combine(spec.walkOffset);
            }
            return version;
        };
        language.complete = [&](std::string_view code, size_t pos, const auto&) {
            return Candidates(code,pos,registry,actor);
        };
        editor.Draw(text, height, language);
    }
};
}
