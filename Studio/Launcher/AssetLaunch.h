#pragma once
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace toy::kit { class PhaseHistory; }

namespace toy::kit::gear { struct PhaseJump; }

namespace toy::launcher {
// One-shot selection handed to the next Studio tool by the launcher.
struct AssetLaunch
{
    std::filesystem::path game;
    std::filesystem::path logical;
    std::string phase;
    // デザイナーで選択可能な作品のうち、現在のビルドでシーン編集に対応するもの。
    std::vector<std::filesystem::path> playableProjects;
    std::shared_ptr<kit::PhaseHistory> phaseHistory{};
    std::shared_ptr<kit::gear::PhaseJump> phaseJump{};
    static AssetLaunch& Current()
    {
        static AssetLaunch selection;
        return selection;
    }
};
}
