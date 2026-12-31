#pragma once

#include "../Audio/EventSound.h"
#include "Input/InputSystem.h"
#include <array>

namespace onitaiji
{
struct PeachCommand
{
    toy::Button button;
    const char* key;
    const char* label;
    float cooldown;
    sound::Cue cue;
};

inline constexpr PeachCommand kLifeCommand{toy::Button::DPadLeft, "←", "生命", 15.f, sound::kLife};
inline constexpr PeachCommand kMemoryCommand{toy::Button::DPadUp, "↑", "記憶", 6.f, sound::kMemory};
inline constexpr PeachCommand kPurifyCommand{toy::Button::DPadRight, "→", "破邪", 4.f, sound::kPurify};
inline constexpr std::array kPeachCommands{kLifeCommand, kMemoryCommand, kPurifyCommand};
} // namespace onitaiji
