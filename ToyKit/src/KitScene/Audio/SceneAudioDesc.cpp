#include "KitScene/Audio/SceneAudioDesc.h"
#include "KitCore/Project/DefinitionPaths.h"
#include <cmath>

namespace toy::kit {

bool SceneAudioDesc::Valid() const
{
    const auto& bgm = *this;
    if (!std::isfinite(bgm.volume) || bgm.volume < 0 || bgm.volume > 1 ||
        !std::isfinite(bgm.fadeInSec) || bgm.fadeInSec < 0 ||
        static_cast<size_t>(bgm.mode) >= std::size(BGMModeNames))
    {
        return false;
    }
    if (bgm.file.empty())
    {
        return bgm.mode != BGMMode::Play;
    }
    const std::filesystem::path path(bgm.file);
    return (bgm.file.starts_with(std::string(DefinitionPaths::BGM) + "/") ||
               bgm.file.starts_with(DefinitionPaths::Prefix(DefinitionPaths::BGM))) &&
           path.has_filename() && path.lexically_normal().generic_string() == bgm.file &&
           bgm.file.find('\\') == std::string::npos;
}

} // namespace toy::kit
