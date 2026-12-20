#pragma once

#include <array>
#include <string>

namespace toy::kit {

// Actor のローカル座標。モデル固有のメッシュ倍率やボーン姿勢には依存しない。
struct CharacterMarker
{
    bool operator==(const CharacterMarker&) const = default;
    std::string id;
    std::array<float, 3> position {};
};

} // namespace toy::kit
