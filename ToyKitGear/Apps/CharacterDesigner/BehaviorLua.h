#pragma once
#include "KitScript/LuaEngine.h"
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

    const ActionUsage& Assist(std::string& text, const rt::CharacterRegistry& registry,
                const CharacterDesc& actor)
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
        const auto cursor = editor.Cursor();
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
            if (cursor < lit.begin || cursor > lit.end)
            {
                continue;
            }
            auto prefix = text.substr(lit.begin, cursor - lit.begin);
            for (const auto& [id, spec] : registry.actions)
            {
                if (!id.starts_with(prefix) || (id == value && lit.closed))
                {
                    continue;
                }
                bool restricted = spec.playerOnly && actor.role != toy::kit::CharacterRole::Player;
                auto label = id + (spec.requiresInput ? "  + input" : "") + "   " + spec.description +
                             (restricted ? Tr("  Player only") : "");
                if (ImGui::Selectable(label.c_str()))
                {
                    auto replacement = lit.Complete(text, spec);
                    text.replace(lit.begin, lit.end - lit.begin + size_t(lit.closed), replacement);
                    auto pos = lit.begin + replacement.size();
                    Open(text);
                    editor.Seek(pos);
                    return usage;
                }
            }
        }
        return usage;
    }

    bool ExitRequested() const { return editor.ExitRequested(); }

    void Draw(std::string& text, float height)
    {
        toy::kit::gear::LuaLanguage language;
        language.help = [](std::string_view code, size_t pos, std::string_view token) {
            return code.substr(0, pos).ends_with("ctx:") ? "ctx:" + std::string(token) : std::string{};
        };
        if (editor.Draw(text, height, language))
            mUsage = ScanActions(text, editor.Source());
    }
};
}
