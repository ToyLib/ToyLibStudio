#pragma once
#include "KitScenario/ScenarioDocument.h"
#include "KitScenario/ScenarioJson.h"
#include "KitEvent/EventDocument.h"

#include <optional>
#include "KitCore/FlowProject.h"
#include "KitScenario/ScenarioPlayer.h"
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace flow_designer {
namespace fs = std::filesystem;

// プリセット ID ごとに、それを持つシーン名を列挙する。
using EnvironmentOptions = std::map<std::string, std::vector<std::string>>;
EnvironmentOptions ScanEnvironments(const toy::kit::DefinitionPaths& paths);

struct CameraOptions
{
    struct Actor
    {
        std::string name;
        std::vector<std::string> markers;
    };
    std::map<std::string, std::vector<std::string>> scenes;
    using Actors = std::map<std::string, Actor>;
    Actors actors;
    std::map<std::string, Actors> casts;
    const Actors& ActorsFor(const std::string& scene) const
    {
        auto it = casts.find(scene);
        return it == casts.end() ? actors : it->second;
    }
    static CameraOptions Scan(const toy::kit::DefinitionPaths& paths);
    void ChangeActor(toy::kit::ScenarioCamera& lookAt, const std::string& id, const std::string& scene = {}) const;
};

using Entry = toy::kit::ScenarioEntry;
using toy::kit::ReadScenarios;

// 全フェーズで共有する配置 ID は Layout.json から取得する。
struct PhaseDraft : toy::kit::PhaseFile
{
    // この下書きで新規台本と同時に作った行だけを追跡する。再読込・シーン変更で破棄される。
    struct DraftScenarioLink
    {
        std::string phase, scenario;
        size_t index;
    };
    std::optional<DraftScenarioLink> draftLink;
    void LinkDraft(const std::string& phase, toy::kit::PhaseScenario trigger);
    void DiscardDraft();
    void RenamePhase(const std::string& from, const std::string& to);
    void RemovePhase(const std::string& id);
    void MoveTriggerUp(const std::string& phase, size_t index);
    void RemoveTrigger(const std::string& phase, size_t index);
    void Open(const toy::kit::DefinitionPaths& paths, const fs::path& scene)
    {
        PhaseFile::Open(paths, scene);
        draftLink.reset();
    }
};

// 編集中のデータを検証したスナップショット。ゲームへの通知は行わない。
class Preview
{
public:
    void Start(const toy::kit::ScenarioDocument& data, const toy::kit::EventRegistry& events, const std::string& from = {});
    void Advance(size_t choice = 0);
    void Back();
    void Restart();
    const std::string& Node() const { return history.back(); }
    const toy::kit::ScenarioLine& Line() const { return scenario.lines.at(Node()); }
    bool CanBack() const { return finished || history.size() > 1; }
    bool Finished() const { return finished; }
    const std::string& Event() const { return event; }

private:
    toy::kit::ScenarioDesc scenario;
    std::vector<std::string> history;
    bool finished = false;
    std::string event;
};
} // namespace flow_designer
