#pragma once

#include "Input/InputSystem.h"
#include <array>
#include <string>

namespace toy::shortcut {

enum class Scope { General, Developer, Studio };

struct Binding
{
    Key key;
    const char* name;
    const char* label;
    Scope scope;
    bool auxiliary;

    std::string Title() const { return std::string(label) + " (" + name + ")"; }
};

// 別窓でも受け付けるのはパネルの開閉だけ。描画設定はゲーム側で操作する。
constexpr Binding Bind(Key key, const char* label, Scope scope, bool auxiliary = false)
{
    constexpr std::array names{"F1", "F2", "F3", "F4", "F5", "F6",
                               "F7", "F8", "F9", "F10", "F11", "F12"};
    return {key, names.at(static_cast<int>(key) - static_cast<int>(Key::F1)), label, scope, auxiliary};
}

inline constexpr auto Help = Bind(Key::F1, "Shortcuts", Scope::General);
inline constexpr auto Volume = Bind(Key::F2, "Volume", Scope::General);
inline constexpr auto Performance = Bind(Key::F3, "Performance", Scope::Developer, true);
inline constexpr auto Monitor = Bind(Key::F4, "Debug Monitor", Scope::Developer, true);
inline constexpr auto Lines = Bind(Key::F5, "Debug lines", Scope::Developer);
inline constexpr auto Colliders = Bind(Key::F6, "Colliders", Scope::Developer);
inline constexpr auto Shadows = Bind(Key::F7, "Shadows", Scope::Developer);
inline constexpr auto VSync = Bind(Key::F8, "VSync", Scope::Developer);
inline constexpr auto Selector = Bind(Key::F9, "Scene Selector", Scope::Studio, true);
inline constexpr auto Editor = Bind(Key::F10, "Scene Editor", Scope::Studio, true);

inline constexpr auto PhaseMonitor = Bind(Key::F11, "Phase Designer Live", Scope::Studio, true);

inline constexpr std::array All{Help, Volume, Performance, Monitor, Lines, Colliders,
                                Shadows, VSync, Selector, Editor, PhaseMonitor};

static_assert([] {
    for (size_t i = 1; i < All.size(); ++i)
    {
        if (All[i - 1].key >= All[i].key)
        {
            return false;
        }
    }
    return true;
}(), "Keep tool keys unique and sorted");

constexpr bool IsAuxiliary(Key key)
{
    for (const auto& binding : All)
    {
        if (binding.key == key)
        {
            return binding.auxiliary;
        }
    }
    return false;
}

} // namespace toy::shortcut
