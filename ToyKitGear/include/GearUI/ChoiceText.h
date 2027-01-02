#pragma once

#include "GearUI/Text.h"
#include <array>

namespace toy::kit::gear
{
// 列挙値と保存用の名前の順序を保ち、Combo の表示だけを翻訳する。
template <std::size_t N>
std::array<const char*, N> ChoiceText(const char* const (&names)[N])
{
    std::array<const char*, N> labels{};
    for (std::size_t i = 0; i < N; ++i)
    {
        labels[i] = Tr(names[i]);
    }
    return labels;
}
}
