#include "KitScript/LuaSourceCache.h"
#include "KitCore/Project/DefinitionPaths.h"
#include "KitEvent/EventDocument.h"
#include "Project.h"
#include "LuaAssist.h"
#include "KitCore/Project/ProjectPaths.h"
#include "KitScript/LuaEngine.h"
#include "Utils/StringUtil.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>
#include <cmath>
#include <iterator>
#include <stdexcept>
#include "GearUI/Text.h"

using toy::kit::gear::Tr;

namespace character_designer {
namespace {
namespace fs = std::filesystem;

} // namespace

// 判定は Kit と共有し、編集画面では修正する行とクリップ番号を示す。
std::string MotionIssue(const CharacterDesc& data, std::size_t clipCount)
{
    using namespace toy::kit::character;
    if (ValidMotions(data, clipCount))
    {
        return {};
    }
    try
    {
        ResolveMotionSpeeds(data);
        ResolveMotionTransitions(data);
    }
    catch (const std::invalid_argument& issue)
    {
        return issue.what();
    }
    std::string issue = Tr("Change the out-of-range clips on the Animation tab.");
    auto report = [&](const char* group, const char* label, int clip) {
        if (static_cast<std::size_t>(clip) >= clipCount)
        {
            issue += std::string(" ") + group + label + " (" + std::to_string(clip) + ")";
        }
    };
    const auto clips = ResolveMotionClips(data);
    for (const auto& a : data.ActionsOf<toy::kit::SkillDesc>())
    {
        if (a.type != toy::kit::SkillType::Melee)
        {
            report("Action / ", a.id.c_str(), clips.contains(a.motion) ? clips.at(a.motion) : -1);
        }
    }
    for (const auto& binding : MotionBindings)
    {
        if (data.RequiresMotion(binding.id) || data.motions.*binding.setting)
        {
            report("", binding.label, data.ResolveMotions().*binding.member);
        }
    }
    for (const auto& [key, index] : data.motions.custom)
    {
        report("PlayMotion / ", key.c_str(), index);
    }
    return issue;
}

const std::vector<LuaTemplate>& LuaTemplates()
{
    static const std::vector<LuaTemplate> templates{
        {"Empty", "Start with empty initialization, input and update functions.", {}},
        {"Timed", "Turn toward the target at regular intervals.", {
            {"intervalSec", 2, {"Check interval", "s", .05f, 60, .05f}}}},
        {"DistanceBased", "Approach, wait or retreat based on the distance to the target.", {
            {"desiredDistance", 4, {"Preferred distance", "m", 0, 100, .1f}},
            {"tolerance", 1, {"Tolerance", "m", 0, 100, .1f}},
            {"forwardSpeed", 3, {"Forward speed", "m/s", .1f, 50, .1f}},
            {"backSpeed", 2, {"Retreat speed", "m/s", .1f, 50, .1f}}}},
        {"RandomChoice", "Randomly choose whether to walk or wait at regular intervals.", {
            {"choiceSec", 3, {"Decision interval", "s", .05f, 60, .05f}},
            {"walkChance", .5f, {"Walking probability", "", 0, 1, .01f}},
            {"radius", 3, {"Movement radius", "m", 0, 100, .1f}},
            {"walkSpeed", 2, {"Walking speed", "m/s", .1f, 50, .1f}}}},
        {"ActionSequence", "Wait for the melee attack to finish, retreat, then approach again.", {
            {"retreatSec", .8f, {"Retreat duration", "s", 0, 10, .05f}}}},
        {"Combat", "Attack in melee range and observe the target until the next attack.", {
            {"cooldownSec", 1, {"Post-attack delay", "s", 0, 60, .05f}}}}
    };
    return templates;
}

BehaviorDraft::Spec LoadLuaTemplate(const Project& project, std::size_t index)
{
    const auto& item = LuaTemplates().at(index);
    using Paths = toy::kit::DefinitionPaths;
    const auto file = project.Paths().Resolve(Paths::StandardLuaTemplates() / Paths::LuaFile(item.name));
    if (!fs::is_regular_file(fs::symlink_status(file)))
    {
        throw std::runtime_error(Tr("Cannot read ") + Utf8(file));
    }
    BehaviorDraft::Spec spec;
    spec.description = Tr(item.description.c_str());
    spec.draftSource = rt::ReadLuaSource(file);
    if (const auto error = toy::kit::LuaEngine::CheckSyntax(*spec.draftSource); !error.empty())
    {
        throw std::runtime_error(Paths::LuaFile(item.name) + " " + error);
    }
    spec.requiredActions = ScanActions(*spec.draftSource).ids;
    for (const auto& param : item.parameters)
    {
        spec.defaults.emplace(param.key, param.value);
        auto field = param.field;
        field.label = Tr(field.label.c_str());
        spec.fields.emplace(param.key, std::move(field));
    }
    return spec;
}

std::vector<CharacterEntry> ListCharacters(const toy::kit::DefinitionPaths& paths)
{
    const auto directory = paths.SourceDirectory(toy::kit::DefinitionPaths::Characters);
    std::vector<CharacterEntry> entries;
    for (const auto& logical : paths.Files(toy::kit::DefinitionPaths::Characters, {".json"}))
    {
        const auto file = paths.Source(logical);
        auto label = Utf8(file.lexically_relative(directory).replace_extension());
        try
        {
            paths.RequireJsonFile(toy::kit::DefinitionPaths::Characters, file, file.stem().string());
            const auto name = toy::kit::character::ReadCharacter(file).name;
            if (!name.empty() && name != label)
            {
                label += "    " + name;
            }
        }
        catch (const std::exception&)
        {
            // 壊れたファイルも一覧に残し、選択時に読み込みエラーを表示する。
        }
        entries.push_back({file, label});
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.file < b.file; });
    return entries;
}

// 選択した実ファイルを、キャラクター定義に保存する Definitions/Models または ToyKit/Models の論理パスに戻す。
// ファイルダイアログから直接選んだ場合も、解決後の拡張子と配置先をここで検査する。
std::string ModelPath(const toy::kit::DefinitionPaths& paths, const fs::path& file)
{
    const auto logical = paths.LogicalModel(file);
    if (!logical.empty())
    {
        const auto ext = StringUtil::ToLower(Utf8(logical.extension()));
        if (ext != ".gltf" && ext != ".glb")
        {
            throw std::runtime_error(Tr("Specify a glTF or GLB model."));
        }
        return Utf8(logical);
    }
    throw std::runtime_error(Tr("Specify a model inside the game's or ToyKit's Models."));
}

int FindClip(const std::vector<std::string>& clips, const std::string& name)
{
    auto lower = [](std::string text)
    {
        for (auto& c : text)
        {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
        return text;
    };
    const auto wanted = lower(name);
    for (std::size_t i = 0; i < clips.size(); ++i)
    {
        if (lower(clips[i]) == wanted)
        {
            return static_cast<int>(i);
        }
    }
    for (std::size_t i = 0; i < clips.size(); ++i)
    {
        if (lower(clips[i].substr(clips[i].rfind('|') + 1)) == wanted)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

} // namespace character_designer
