#include "KitStudio/DirectionDocument.h"
#include "../KitCore/SourceFile.h"
#include "KitScene/SceneLayoutDocument.h"
#include "../JsonDocument.h"
#include <algorithm>
#include <cmath>

namespace toy::kit
{
namespace
{
using Json = nlohmann::json;

void ValidateRules(const std::string& id, const CutDesc& cut)
{
    const auto& rules = cut.rules;
    if (rules.shotCount && rules.shotCount != cut.shots.size())
    {
        throw std::invalid_argument(id + " requires " + std::to_string(rules.shotCount) + " shots");
    }
    const auto cue = [&](const std::string& name)
    {
        if (!cut.cues.contains(name))
        {
            throw std::invalid_argument("Missing cue: " + id + "/" + name);
        }
        return cut.cues.at(name);
    };
    float caption = -1.f;
    for (const auto& name : rules.required)
    {
        const float at = cue(name);
        if (name.starts_with("Caption"))
        {
            if (at <= caption || at >= cut.Duration())
            {
                throw std::invalid_argument("Invalid caption timing: " + id + "/" + name);
            }
            caption = at;
        }
    }
    for (const auto& [name, seconds] : rules.minTail)
    {
        if (!std::isfinite(seconds) || seconds <= 0.f || cut.Duration() - cue(name) < seconds)
        {
            throw std::invalid_argument("Insufficient time after " + id + "/" + name);
        }
    }
    // @0 は開始、@N は第 N ショット終了、@end はカット終了。
    const auto time = [&](const std::string& name)
    {
        if (name == "@end")
        {
            return cut.Duration();
        }
        float at{};
        for (std::size_t i = 0; i <= cut.shots.size(); ++i)
        {
            if (name == "@" + std::to_string(i))
            {
                return at;
            }
            if (i < cut.shots.size())
            {
                at += cut.shots[i].duration;
            }
        }
        return cue(name);
    };
    float previous = -1.f;
    std::string last;
    for (const auto& name : rules.order)
    {
        const float at = time(name);
        if (at <= previous)
        {
            throw std::invalid_argument(id + " requires " + last + " < " + name);
        }
        previous = at;
        last = name;
    }
}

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
        auto& row = cuts[id];
        row = {{"shots", shots}, {"cues", cut.cues}};
        const auto& rules = cut.rules;
        if (rules != CutRules{})
        {
            row["rules"] = {{"shotCount", rules.shotCount}, {"required", rules.required},
                            {"order", rules.order}, {"minTail", rules.minTail}};
        }
        if (!cut.origin.empty())
        {
            row["origin"] = cut.origin;
        }
        for (const auto& [name, track] : cut.parallel)
        {
            row["parallel"][name] = {{"begin", track.begin}, {"end", track.end}, {"target", track.target}};
        }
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
        if (value.contains("rules"))
        {
            const auto& rules = value.at("rules");
            rules.at("shotCount").get_to(cut.rules.shotCount);
            rules.at("required").get_to(cut.rules.required);
            rules.at("order").get_to(cut.rules.order);
            rules.at("minTail").get_to(cut.rules.minTail);
        }
        cut.origin = value.value("origin", std::string{});
        if (value.contains("parallel"))
        {
            for (const auto& [name, track] : value.at("parallel").items())
            {
                cut.parallel[name] = {track.at("begin").get<std::string>(), track.at("end").get<std::string>(),
                                      track.at("target").get<std::string>()};
            }
        }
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
        if (value.contains("rules"))
        {
            value["rules"]["minTail"] = data.cuts.at(id).rules.minTail;
        }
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

void DirectionDocument::Validate(const DirectionDesc& data, const SceneLayoutDesc* layout)
{
    for (const auto& [id, cut] : data.cuts)
    {
        if (!DefinitionPaths::ValidId(id) || cut.shots.empty() || !std::isfinite(cut.Duration()))
        {
            throw std::invalid_argument("Invalid cut or empty shot list");
        }
        ValidateRules(id, cut);
        const auto checkPlacement = [&](const std::string& target)
        {
            if (!DefinitionPaths::ValidId(target) ||
                (layout && std::ranges::count(layout->staticObjects, target, &PlacementDesc::targetId) != 1))
            {
                throw std::invalid_argument("Invalid placement in " + id + ": " + target);
            }
        };
        if (!cut.origin.empty())
        {
            checkPlacement(cut.origin);
        }
        for (auto it = cut.parallel.begin(); it != cut.parallel.end(); ++it)
        {
            const auto& [name, track] = *it;
            checkPlacement(track.target);
            if (!DefinitionPaths::ValidId(name) || !cut.cues.contains(track.begin) || !cut.cues.contains(track.end) ||
                cut.cues.at(track.begin) >= cut.cues.at(track.end))
            {
                throw std::invalid_argument("Invalid interval " + id + "/" + name + ": " + track.begin + " < " + track.end);
            }
            for (auto prev = cut.parallel.begin(); prev != it; ++prev)
            {
                const auto& other = prev->second;
                if (track.target == other.target && cut.cues.at(track.begin) < cut.cues.at(other.end) &&
                    cut.cues.at(other.begin) < cut.cues.at(track.end))
                {
                    throw std::invalid_argument("Overlapping tracks in " + id + ": " + prev->first + ", " + name);
                }
            }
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
    mLayout = paths.SceneDestination(DefinitionPaths::ScenePath(scene, DefinitionPaths::SceneFile::Layout),
                                     DefinitionPaths::SceneFile::Layout);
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
    std::optional<SceneLayoutDocument> layout;
    if (std::ranges::any_of(data.cuts, [](const auto& entry)
        {
            return !entry.second.origin.empty() || !entry.second.parallel.empty();
        }))
    {
        layout = LoadSceneLayout(mLayout.string());
        if (!layout)
        {
            throw std::invalid_argument("Cannot resolve direction references without a saved layout");
        }
    }
    Validate(data, layout ? &layout->desc : nullptr);
    if (!detail::SaveJsonFromText(mFile, Encode(data), mSource))
    {
        throw std::runtime_error("Save failed. Check external changes and file permissions.");
    }
    mSource = detail::ReadSourceFile(mFile);
    mBaseline = Decode(mSource);
}
}
