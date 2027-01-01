#include "KitScenario/Direction/DirectionDocument.h"
#include "KitScenario/Phase/PhaseJson.h"
#include "../../KitCore/Project/SourceFile.h"
#include "KitScene/Layout/SceneLayoutDocument.h"
#include "../../JsonDocument.h"
#include "KitScenario/Cutscene/ShotSequence.h"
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
    for (auto index : rules.fixedBlends)
    {
        if (index >= cut.shots.size() || cut.shots[index].blend != 0.f)
        {
            throw std::invalid_argument("Game controls blend: " + id);
        }
    }
    const auto cue = [&](const std::string& name)
    {
        if (!cut.cues.contains(name))
        {
            throw std::invalid_argument("Missing cue: " + id + "/" + name);
        }
        return cut.cues.at(name);
    };
    for (const auto& name : rules.required)
    {
        cue(name);
    }
    if ((rules.requireCaptions || !rules.captions.empty() || !cut.captionLines.empty()) &&
        cut.captionLines.size() != rules.captions.size() + 1)
    {
        throw std::invalid_argument("Invalid caption count: " + id + " expected " +
            std::to_string(rules.captions.size() + 1) + ", got " + std::to_string(cut.captionLines.size()));
    }
    float caption = -1.f;
    for (const auto& name : rules.captions)
    {
        const float at = cue(name);
        if (name == rules.leadInCue || at <= caption || at >= cut.Duration())
        {
            throw std::invalid_argument("Invalid caption timing: " + id + "/" + name);
        }
        caption = at;
    }
    for (const auto& [name, seconds] : rules.minTail)
    {
        if (!std::isfinite(seconds) || seconds <= 0.f || cut.Duration() - cue(name) < seconds)
        {
            throw std::invalid_argument("Insufficient time after " + id + "/" + name);
        }
    }
    float previous = -1.f;
    std::string last;
    for (const auto& name : rules.order)
    {
        const float at = cut.Time(name);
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
            if (shot.tracking)
            {
                const auto& track = *shot.tracking;
                shots.back()["tracking"] = {{"subject", track.subject}, {"destination", track.destination},
                    {"travelEye", track.travelEye}, {"leadZ", track.leadZ}, {"bobHeight", track.bobHeight},
                    {"angularSpeed", track.angularSpeed}};
            }
        }
        auto& row = cuts[id];
        row = {{"shots", shots}, {"cues", cut.cues}};
        const auto& rules = cut.rules;
        if (!cut.captionLines.empty())
        {
            row["captionLines"] = cut.captionLines;
        }
        if (rules != CutRules{})
        {
            row["rules"] = {{"shotCount", rules.shotCount}, {"required", rules.required},
                            {"order", rules.order}, {"minTail", rules.minTail}};
            if (rules.basePreviewOnly)
            {
                row["rules"]["basePreviewOnly"] = true;
            }
            if (rules.requireCaptions)
            {
                row["rules"]["requireCaptions"] = true;
            }
            if (rules.requireOrigin)
            {
                row["rules"]["requireOrigin"] = rules.requireOrigin;
            }
            if (rules.objectTracks.size())
            {
                row["rules"]["objectTracks"] = rules.objectTracks;
            }
            if (rules.npcTracks.size())
            {
                row["rules"]["npcTracks"] = rules.npcTracks;
            }
            if (rules.companionTracks.size())
            {
                row["rules"]["companionTracks"] = rules.companionTracks;
            }
            if (rules.playerTracks.size())
            {
                row["rules"]["playerTracks"] = rules.playerTracks;
            }
            if (!rules.npcShots.empty())
            {
                row["rules"]["npcShots"] = rules.npcShots;
            }
            if (!rules.objectShots.empty())
            {
                row["rules"]["objectShots"] = rules.objectShots;
            }
            if (!rules.movingShots.empty())
            {
                row["rules"]["movingShots"] = rules.movingShots;
            }
            if (!rules.captions.empty())
            {
                row["rules"]["captions"] = rules.captions;
            }
            if (!rules.leadInCue.empty())
            {
                row["rules"]["leadInCue"] = rules.leadInCue;
            }
            if (!rules.trackOrder.empty())
            {
                row["rules"]["trackOrder"] = rules.trackOrder;
            }
            if (!rules.gapCues.empty())
            {
                row["rules"]["gapCues"] = rules.gapCues;
            }
            if (!rules.subjectTypes.empty())
            {
                row["rules"]["subjectTypes"] = rules.subjectTypes;
            }
            if (!rules.presentIn.empty())
            {
                row["rules"]["presentIn"] = rules.presentIn;
            }
            for (const auto& [name, rule] : rules.interactIn)
            {
                row["rules"]["interactIn"][name] = {{"shot", rule.shot}, {"count", rule.count}, {"next", rule.next}};
            }
            if (!rules.dialoguePhase.empty())
            {
                row["rules"]["dialoguePhase"] = rules.dialoguePhase;
            }
            if (!rules.fixedBlends.empty())
            {
                row["rules"]["fixedBlends"] = rules.fixedBlends;
            }
            if (rules.sameTarget.size())
            {
                row["rules"]["sameTarget"] = rules.sameTarget;
            }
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
        cut.captionLines = value.value("captionLines", cut.captionLines);
        if (value.contains("rules"))
        {
            const auto& rules = value.at("rules");
            rules.at("shotCount").get_to(cut.rules.shotCount);
            rules.at("required").get_to(cut.rules.required);
            rules.at("order").get_to(cut.rules.order);
            rules.at("minTail").get_to(cut.rules.minTail);
            cut.rules.requireCaptions = rules.value("requireCaptions", false);
            cut.rules.requireOrigin = rules.value("requireOrigin", cut.rules.requireOrigin);
            cut.rules.objectTracks = rules.value("objectTracks", cut.rules.objectTracks);
            cut.rules.npcTracks = rules.value("npcTracks", cut.rules.npcTracks);
            cut.rules.companionTracks = rules.value("companionTracks", cut.rules.companionTracks);
            cut.rules.playerTracks = rules.value("playerTracks", cut.rules.playerTracks);
            cut.rules.npcShots = rules.value("npcShots", cut.rules.npcShots);
            cut.rules.objectShots = rules.value("objectShots", cut.rules.objectShots);
            cut.rules.movingShots = rules.value("movingShots", cut.rules.movingShots);
            cut.rules.captions = rules.value("captions", cut.rules.captions);
            cut.rules.leadInCue = rules.value("leadInCue", cut.rules.leadInCue);
            cut.rules.trackOrder = rules.value("trackOrder", cut.rules.trackOrder);
            cut.rules.gapCues = rules.value("gapCues", cut.rules.gapCues);
            cut.rules.subjectTypes = rules.value("subjectTypes", cut.rules.subjectTypes);
            cut.rules.presentIn = rules.value("presentIn", cut.rules.presentIn);
            if (rules.contains("interactIn"))
            {
                for (const auto& [name, row] : rules.at("interactIn").items())
                {
                    cut.rules.interactIn[name] = {row.at("shot").get<std::size_t>(), row.at("count").get<int>(),
                                                  row.at("next").get<std::string>()};
                }
            }
            cut.rules.dialoguePhase = rules.value("dialoguePhase", cut.rules.dialoguePhase);
            cut.rules.fixedBlends = rules.value("fixedBlends", cut.rules.fixedBlends);
            cut.rules.basePreviewOnly = rules.value("basePreviewOnly", false);
            cut.rules.sameTarget = rules.value("sameTarget", cut.rules.sameTarget);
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
            if (row.contains("tracking"))
            {
                const auto& obj = row.at("tracking");
                auto& track = shot.tracking.emplace();
                obj.at("subject").get_to(track.subject);
                obj.at("destination").get_to(track.destination);
                obj.at("travelEye").get_to(track.travelEye);
                obj.at("leadZ").get_to(track.leadZ);
                obj.at("bobHeight").get_to(track.bobHeight);
                obj.at("angularSpeed").get_to(track.angularSpeed);
            }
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
            if (row.contains("tracking"))
            {
                for (const auto* key : {"leadZ", "bobHeight", "angularSpeed"})
                {
                    auto& value = row.at("tracking").at(key);
                    value = value.get<float>();
                }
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

float CutDesc::Time(const std::string& name) const
{
    if (name == "@end")
    {
        return Duration();
    }
    if (name.starts_with('@'))
    {
        float at = LeadIn();
        for (std::size_t i = 0; i <= shots.size(); ++i)
        {
            if (name == "@" + std::to_string(i))
            {
                return i == 0 ? 0.f : at;
            }
            if (i < shots.size())
            {
                at += shots[i].duration;
            }
        }
    }
    if (!cues.contains(name))
    {
        throw std::invalid_argument("Missing cut time: " + name);
    }
    return cues.at(name);
}

std::pair<float, float> CutDesc::Interval(const std::string& name) const
{
    const auto& track = parallel.at(name);
    return {Time(track.begin), Time(track.end)};
}

std::size_t CutDesc::CaptionIndex(float elapsed) const
{
    std::size_t index{};
    for (const auto& name : rules.captions)
    {
        if (elapsed >= cues.at(name))
        {
            ++index;
        }
    }
    return index;
}

const std::string& CutDesc::CaptionAt(float elapsed) const
{
    static const std::string kEmpty;
    return captionLines.empty() ? kEmpty : captionLines.at(CaptionIndex(elapsed));
}

float CutDesc::LeadIn() const
{
    if (rules.leadInCue.empty())
    {
        return 0.f;
    }
    if (!cues.contains(rules.leadInCue))
    {
        throw std::invalid_argument("Missing lead-in cue: " + rules.leadInCue);
    }
    return cues.at(rules.leadInCue);
}

float CutDesc::Duration() const
{
    float seconds = LeadIn();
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
        const auto requireTracking = [&](std::size_t index) -> const TrackingDesc&
        {
            if (index >= cut.shots.size() || !cut.shots[index].tracking)
            {
                throw std::invalid_argument("Missing tracking shot: " + id);
            }
            return *cut.shots[index].tracking;
        };
        const auto requireSubjects = [&](const auto& indices, auto member)
        {
            for (auto index : indices)
            {
                const auto& subject = requireTracking(index).subject;
                if (layout && std::ranges::count(layout->*member, subject, &PlacementDesc::targetId) != 1)
                {
                    throw std::invalid_argument("Wrong tracking subject kind: " + id + "/" + subject);
                }
            }
        };
        for (const auto& [type, index] : cut.rules.subjectTypes)
        {
            const auto& subject = requireTracking(index).subject;
            const auto matches = [&](const PlacementDesc& row)
            {
                return row.targetId == subject && row.type == type;
            };
            if (layout && !std::ranges::any_of(layout->npcs, matches) &&
                !std::ranges::any_of(layout->staticObjects, matches))
            {
                throw std::invalid_argument("Expected " + type + " for " + subject);
            }
        }
        requireSubjects(cut.rules.npcShots, &SceneLayoutDesc::npcs);
        requireSubjects(cut.rules.objectShots, &SceneLayoutDesc::staticObjects);
        for (auto index : cut.rules.movingShots)
        {
            if (requireTracking(index).destination.empty())
            {
                throw std::invalid_argument("Missing destination: " + id);
            }
        }
        const auto& rules = cut.rules;
        if (rules.requireOrigin && cut.origin.empty())
        {
            throw std::invalid_argument("Missing origin: " + id);
        }
        const auto targetOf = [&](const std::string& name) -> const std::string&
        {
            if (!cut.parallel.contains(name))
            {
                throw std::invalid_argument("Missing track: " + id + "/" + name);
            }
            return cut.parallel.at(name).target;
        };
        const auto requireTracks = [&](const auto& names, auto member)
        {
            for (const auto& name : names)
            {
                const auto& target = targetOf(name);
                if (layout && std::ranges::count(layout->*member, target, &PlacementDesc::targetId) != 1)
                {
                    throw std::invalid_argument("Wrong placement kind: " + id + "/" + name);
                }
            }
        };
        requireTracks(rules.objectTracks, &SceneLayoutDesc::staticObjects);
        requireTracks(rules.npcTracks, &SceneLayoutDesc::npcs);
        requireTracks(rules.companionTracks, &SceneLayoutDesc::companions);
        for (const auto& name : rules.playerTracks)
        {
            if (targetOf(name) != "Player" || (layout && !layout->player))
            {
                throw std::invalid_argument("Expected player: " + id + "/" + name);
            }
        }
        for (const auto& [first, second] : rules.sameTarget)
        {
            if (targetOf(first) != targetOf(second))
            {
                throw std::invalid_argument("Different targets: " + first + "/" + second);
            }
        }
        const auto gap = [&](const std::string& before, const std::string& after)
        {
            targetOf(before);
            targetOf(after);
            const float begin = cut.Interval(before).second;
            const float end = cut.Interval(after).first;
            if (begin > end)
            {
                throw std::invalid_argument(id + " requires " + before + " before " + after);
            }
            return std::pair{begin, end};
        };
        for (const auto& [before, after] : rules.trackOrder)
        {
            gap(before, after);
        }
        for (const auto& [name, tracks] : rules.gapCues)
        {
            const auto [begin, end] = gap(tracks[0], tracks[1]);
            if (!cut.cues.contains(name) || cut.cues.at(name) <= begin || cut.cues.at(name) >= end)
            {
                throw std::invalid_argument("Cue outside track gap: " + id + "/" + name);
            }
        }
        const auto checkPlacement = [&](const std::string& target, bool actor)
        {
            if (!DefinitionPaths::ValidId(target))
            {
                throw std::invalid_argument("Invalid placement ID: " + target);
            }
            if (!layout)
            {
                return;
            }
            auto count = std::ranges::count(layout->staticObjects, target, &PlacementDesc::targetId);
            if (actor)
            {
                count += std::ranges::count(layout->npcs, target, &PlacementDesc::targetId);
                count += std::ranges::count(layout->companions, target, &PlacementDesc::targetId);
                count += target == "Player" && layout->player.has_value();
            }
            if (count != 1)
            {
                throw std::invalid_argument("Invalid placement in " + id + ": " + target);
            }
        };
        if (!cut.origin.empty())
        {
            checkPlacement(cut.origin, false);
        }
        for (auto it = cut.parallel.begin(); it != cut.parallel.end(); ++it)
        {
            const auto& [name, track] = *it;
            checkPlacement(track.target, true);
            const auto [begin, end] = cut.Interval(name);
            if (!DefinitionPaths::ValidId(name) || begin >= end)
            {
                throw std::invalid_argument("Invalid interval " + id + "/" + name + ": " + track.begin + " < " + track.end);
            }
            for (auto prev = cut.parallel.begin(); prev != it; ++prev)
            {
                const auto& other = prev->second;
                if (track.target == other.target && begin < cut.Time(other.end) && cut.Time(other.begin) < end)
                {
                    throw std::invalid_argument("Overlapping tracks in " + id + ": " + prev->first + ", " + name);
                }
            }
        }
        for (const auto& shot : cut.shots)
        {
            const auto finite = [](float x) { return std::isfinite(x); };
            if (shot.tracking)
            {
                const auto& track = *shot.tracking;
                const auto index = static_cast<std::size_t>(&shot - cut.shots.data());
                if (std::ranges::find(cut.rules.npcShots, index) == cut.rules.npcShots.end() &&
                    std::ranges::find(cut.rules.objectShots, index) == cut.rules.objectShots.end())
                {
                    throw std::invalid_argument("Undeclared tracking shot: " + id);
                }
                if (!DefinitionPaths::ValidId(track.subject) || !finite(track.leadZ) ||
                    !finite(track.bobHeight) || !finite(track.angularSpeed) ||
                    (track.travelEye && &shot == &cut.shots.front()) ||
                    (!track.destination.empty() && (!DefinitionPaths::ValidId(track.destination) ||
                        (layout && !layout->FindMarker(track.destination)))) ||
                    (layout && std::ranges::count(layout->npcs, track.subject, &PlacementDesc::targetId) +
                        std::ranges::count(layout->staticObjects, track.subject, &PlacementDesc::targetId) != 1))
                {
                    throw std::invalid_argument("Invalid tracking shot: " + id);
                }
                if (layout)
                {
                    const auto i = static_cast<std::size_t>(&shot - cut.shots.data());
                    const float start = i ? cut.Time("@" + std::to_string(i)) : cut.LeadIn();
                    for (float t : {0.f, .5f, 1.f})
                    {
                        const auto frame = cutscene::SampleShot(cut, i, Vector3::Zero, layout, t, start + t * shot.duration);
                        if ((frame.eye - frame.target).IsZero())
                        {
                            throw std::invalid_argument("Coincident camera and target: " + id);
                        }
                    }
                }
            }
            if (!std::ranges::all_of(shot.eye, finite) || !std::ranges::all_of(shot.target, finite) ||
                (!shot.tracking && shot.eye[0] == shot.target[0] && shot.eye[2] == shot.target[2]) ||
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

DirectionDocument::DirectionDocument(const DefinitionPaths& paths, const std::string& scene, LoadMode mode)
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
    if (mode == LoadMode::Runtime)
    {
        ValidateReferences(mBaseline);
    }
}

bool DirectionDocument::ChangedOnDisk() const
{
    return std::filesystem::exists(mFile) ? !Exists() || detail::ReadSourceFile(mFile) != mSource : Exists();
}

void DirectionDocument::ValidateReferences(const DirectionDesc& data, const SceneLayoutDesc* layoutDraft,
                                           const PhaseDesc* phaseDraft) const
{
    std::optional<SceneLayoutDocument> layout;
    if (!layoutDraft && std::ranges::any_of(data.cuts, [](const auto& entry)
        {
            return !entry.second.origin.empty() || !entry.second.parallel.empty() ||
                std::ranges::any_of(entry.second.shots, [](const auto& shot) { return shot.tracking.has_value(); });
        }))
    {
        layout = LoadSceneLayout(mLayout.string());
        if (!layout)
        {
            throw std::invalid_argument("Cannot resolve direction references without a saved layout");
        }
        layoutDraft = &layout->desc;
    }
    Validate(data, layoutDraft);
    if (phaseDraft)
    {
        phaseDraft->Validate();
        ValidatePhases(data, *phaseDraft);
        return;
    }
    const auto file = DefinitionPaths::SceneFileIn(mFile.parent_path(), DefinitionPaths::SceneFile::Phases);
    if (!std::filesystem::exists(file))
    {
        ValidatePhases(data, PhaseDesc{});
        return;
    }
    // パネルの再描画では外部変更を検出し、内容が同じ間は再解析を省く。
    auto source = detail::ReadSourceFile(file);
    if (!mCachedPhases || source != mPhaseSource)
    {
        mCachedPhases = std::make_shared<PhaseDesc>(ParsePhases(source));
        mPhaseSource = std::move(source);
    }
    ValidatePhases(data, *mCachedPhases);
}

void DirectionDocument::ValidatePhases(const DirectionDesc& data, const PhaseDesc& phases)
{
    for (const auto& [name, phase] : phases.phases)
    {
        for (const auto& route : phase.transitions)
        {
            if (!route.afterCut.empty() && (!data.cuts.contains(route.afterCut) ||
                data.cuts.at(route.afterCut).rules.dialoguePhase != name))
            {
                throw std::invalid_argument("Unexpected afterCut: " + name + "/" + route.afterCut);
            }
        }
    }
    for (const auto& [id, cut] : data.cuts)
    {
        const auto& dialogue = cut.rules.dialoguePhase;
        if (!dialogue.empty() && (!phases.phases.contains(dialogue) ||
            phases.phases.at(dialogue).ScenarioAfterCut(id).empty()))
        {
            throw std::invalid_argument("Missing dialogue: " + dialogue + "/" + id);
        }
        const auto subjectIn = [&](const std::string& name, std::size_t index) -> const std::string&
        {
            if (!phases.phases.contains(name) || index >= cut.shots.size() || !cut.shots[index].tracking)
            {
                throw std::invalid_argument("Missing phase or tracking: " + id + "/" + name);
            }
            return cut.shots[index].tracking->subject;
        };
        for (const auto& [name, index] : cut.rules.presentIn)
        {
            const auto& subject = subjectIn(name, index);
            if (!phases.phases.at(name).Present(subject))
            {
                throw std::invalid_argument("Missing NPC: " + name + "/" + subject);
            }
        }
        for (const auto& [name, rule] : cut.rules.interactIn)
        {
            const auto& subject = subjectIn(name, rule.shot);
            const auto& phase = phases.phases.at(name);
            const auto activates = [&](const PhaseTransition& route)
            {
                return route.when.Matches({.name = Events::Interaction::Activated, .payload = {{"placementId", subject}}});
            };
            const auto route = std::ranges::find_if(phase.transitions, activates);
            if (!phase.interactions.contains(subject) || !phase.interactions.at(subject) ||
                route == phase.transitions.end() || !route->when.filter.contains("placementId") ||
                rule.count < 1 || route->when.count != rule.count || route->next != rule.next ||
                !phases.phases.contains(rule.next) || std::ranges::count_if(phase.transitions, activates) != 1)
            {
                throw std::invalid_argument("Missing interaction: " + name + "/" + subject);
            }
        }
    }
}

void DirectionDocument::Save(const DirectionDesc& data)
{
    ValidateReferences(data);
    if (!detail::SaveJsonFromText(mFile, Encode(data), mSource))
    {
        throw std::runtime_error("Save failed. Check external changes and file permissions.");
    }
    mSource = detail::ReadSourceFile(mFile);
    mBaseline = Decode(mSource);
}
}
