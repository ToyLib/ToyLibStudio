#pragma once
#include "KitEvent/EventDocument.h"

#include <optional>
#include "KitPhase/PhaseDesc.h"
#include "KitScenario/ScenarioPlayer.h"
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace flow_designer {
namespace fs = std::filesystem;

// プリセット ID ごとに、それを持つシーン名を列挙する。
using EnvironmentOptions = std::map<std::string, std::vector<std::string>>;
EnvironmentOptions ScanEnvironments(const fs::path& assets);

struct CameraOptions
{
    struct Actor
    {
        std::string name;
        std::vector<std::string> markers;
    };
    std::map<std::string, std::vector<std::string>> scenes;
    std::map<std::string, Actor> actors;
    static CameraOptions Scan(const fs::path& assets);
    void ChangeActor(toy::kit::ScenarioCamera& lookAt, const std::string& id) const;
};

using Entry = toy::kit::ScenarioEntry;
using toy::kit::ScanScenarios;

// 全フェーズで共有する配置 ID は Layout.json から取得する。
struct PhaseDraft
{
    fs::path file;
    toy::kit::PhaseDocument data, baseline;
    std::optional<std::string> source;
    std::vector<std::string> npcs, spawners;
    bool missingIDs = false;

    // この下書きで新規台本と同時に作った行だけを追跡する。再読込・シーン変更で破棄される。
    struct NewTalk
    {
        std::string phase, scenario;
        size_t index;
    };
    std::optional<NewTalk> newTalk;
    void LinkDraft(const std::string& phase, toy::kit::PhaseTalk talk);
    void DiscardDraft();
    void RenamePhase(const std::string& from, const std::string& to);
    void RemovePhase(const std::string& id);
    void MoveTalkUp(const std::string& phase, size_t index);
    void RemoveTalk(const std::string& phase, size_t index);
    std::vector<std::string> UnknownTargets(const toy::kit::PhaseDefinition& phase, bool enemy) const;
    void Open(const fs::path& scene);
    void Save(const std::vector<Entry>& scenarios, const toy::kit::EventRegistry& events);
    bool Dirty() const { return data != baseline; }
};

struct Document
{
    fs::path file;
    toy::kit::ScenarioDocument data, baseline;
    std::optional<std::string> source;

    void New(const fs::path& root, const std::string& eventID);
    void Open(const fs::path& path);
    void Save(const toy::kit::EventRegistry& events);
    bool Dirty() const { return data != baseline; }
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
