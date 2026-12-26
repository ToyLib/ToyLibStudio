#pragma once

#include <string>

namespace toy::kit {

enum class BGMMode { Play, Stop, Continue };
inline constexpr const char* BGMModeNames[] = {"Play", "Stop", "Continue"};

struct SceneAudioDesc
{
    bool Valid() const;
    bool operator==(const SceneAudioDesc&) const = default;
    BGMMode mode { BGMMode::Continue };
    std::string file;
    float volume    { 1 };
    float fadeInSec { 0 };
};

} // namespace toy::kit
