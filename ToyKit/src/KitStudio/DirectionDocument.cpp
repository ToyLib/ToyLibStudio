#include "KitStudio/DirectionDocument.h"
#include "../KitCore/SourceFile.h"
#include "../JsonDocument.h"
#include <algorithm>
#include <cmath>

namespace toy::kit
{
namespace
{
using Json = nlohmann::json;

Json Encode(const DirectionDesc& data)
{
    Json cuts = Json::object();
    Json battles = Json::object();
    for (const auto& [id, cut] : data.cuts)
    {
        Json shots = Json::array();
        for (const auto& shot : cut.shots)
        {
            shots.push_back({{"eye", shot.eye}, {"target", shot.target}, {"blend", shot.blend}, {"duration", shot.duration}});
        }
        cuts[id] = {{"shots", shots}, {"cues", cut.cues}};
    }
    for (const auto& [id, battle] : data.battles)
    {
        battles[id] = {{"transitionPercent", battle.transitionPercent}};
    }
    return {{"version", 1}, {"cuts", cuts}, {"battles", battles}};
}

DirectionDesc Decode(const std::string& text)
{
    const auto json = Json::parse(text);
    DirectionDesc data;
    for (const auto& [id, value] : json.at("cuts").items())
    {
        auto& cut = data.cuts[id];
        value.at("cues").get_to(cut.cues);
        for (const auto& row : value.at("shots"))
        {
            ShotDesc shot;
            row.at("eye").get_to(shot.eye);
            row.at("target").get_to(shot.target);
            row.at("blend").get_to(shot.blend);
            row.at("duration").get_to(shot.duration);
            cut.shots.push_back(shot);
        }
    }
    for (const auto& [id, value] : json.at("battles").items())
    {
        const auto& percent = value.at("transitionPercent");
        if (!percent.is_number_integer() || percent < 1 || percent > 99)
        {
            throw std::runtime_error("Invalid transition HP");
        }
        data.battles[id].transitionPercent = percent.get<int>();
    }
    DirectionDocument::Validate(data);
    // float への丸めは許容し、未知の項目の消失は防ぐ。
    auto normalized = json;
    for (auto& [id, value] : normalized.at("cuts").items())
    {
        value["cues"] = data.cuts.at(id).cues;
        for (auto& row : value.at("shots"))
        {
            for (const auto* key : {"eye", "target"})
            {
                if (row.at(key).size() != 3)
                {
                    throw std::runtime_error("Invalid camera vector");
                }
                row[key] = row.at(key).get<std::array<float, 3>>();
            }
            for (const auto* key : {"blend", "duration"})
            {
                row[key] = row.at(key).get<float>();
            }
        }
    }
    if (normalized != Encode(data))
    {
        throw std::runtime_error("Invalid direction document");
    }
    return data;
}
}

float CutDesc::Duration() const
{
    float seconds{};
    for (const auto& shot : shots)
    {
        seconds += shot.duration;
    }
    return seconds;
}

int BattleDesc::TransitionHP(int maxHp) const
{
    if (maxHp < 2 || transitionPercent < 1 || transitionPercent > 99)
    {
        throw std::invalid_argument("Invalid battle HP range");
    }
    return std::max(1, static_cast<int>(static_cast<long long>(maxHp) * transitionPercent / 100));
}

void DirectionDocument::Validate(const DirectionDesc& data)
{
    for (const auto& [id, cut] : data.cuts)
    {
        if (!DefinitionPaths::ValidId(id) || cut.shots.empty() || !std::isfinite(cut.Duration()))
        {
            throw std::invalid_argument("Invalid cut or empty shot list");
        }
        for (const auto& shot : cut.shots)
        {
            const auto finite = [](float x) { return std::isfinite(x); };
            if (!std::ranges::all_of(shot.eye, finite) || !std::ranges::all_of(shot.target, finite) ||
                (shot.eye[0] == shot.target[0] && shot.eye[2] == shot.target[2]) ||
                !finite(shot.blend) || !finite(shot.duration) || shot.duration <= 0.f ||
                shot.blend < 0.f || shot.blend > shot.duration)
            {
                throw std::invalid_argument("Invalid camera or shot duration: " + id);
            }
        }
        for (const auto& [name, time] : cut.cues)
        {
            if (!DefinitionPaths::ValidId(name) || !std::isfinite(time) || time < 0.f || time > cut.Duration())
            {
                throw std::invalid_argument("Cue outside cut: " + name);
            }
        }
    }
    for (const auto& [id, battle] : data.battles)
    {
        if (!DefinitionPaths::ValidId(id))
        {
            throw std::invalid_argument("Invalid battle ID");
        }
        battle.TransitionHP(100);
    }
}

DirectionDocument::DirectionDocument(const DefinitionPaths& paths, const std::string& scene)
{
    constexpr auto kind = DefinitionPaths::SceneFile::Direction;
    mFile = paths.SceneDestination(DefinitionPaths::ScenePath(scene, kind), kind);
    if (mFile.empty())
    {
        throw std::runtime_error("Invalid direction path");
    }
    if (std::filesystem::exists(mFile))
    {
        mSource = detail::ReadSourceFile(mFile);
        mBaseline = Decode(mSource);
    }
}

bool DirectionDocument::ChangedOnDisk() const
{
    return std::filesystem::exists(mFile) ? !Exists() || detail::ReadSourceFile(mFile) != mSource : Exists();
}

void DirectionDocument::Save(const DirectionDesc& data)
{
    Validate(data);
    if (!detail::SaveJsonFromText(mFile, Encode(data), mSource))
    {
        throw std::runtime_error("Save failed. Check external changes and file permissions.");
    }
    mSource = detail::ReadSourceFile(mFile);
    mBaseline = Decode(mSource);
}
}
