#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace toy::kit {

struct PhaseAction
{
    enum class Kind { StopSpawner, StartSpawner, SpawnNPC };
    Kind kind;
    std::string target;
};

struct PhaseTalk
{
    std::string target, scenario, playerRole, prompt;
    float radius;
    bool requireGrounded;
};

struct PhaseDefinition
{
    std::vector<PhaseAction> onEnter, onExit;
    std::vector<PhaseTalk> events;
    std::map<std::string, std::string> signals;
    int defeatCount = 0;
    std::string defeatTarget;
};

struct PhaseDocument
{
    std::string initial;
    std::map<std::string, PhaseDefinition> phases;
    std::set<std::string> deferredNPCs;
};

// Phases.json の全遷移先を検査してから返す。
PhaseDocument ParsePhases(const std::string& json);
PhaseDocument ReadPhases(const std::filesystem::path& file);

class PhaseController
{
public:
    using Execute = std::function<void(const PhaseAction&)>;
    void Start(PhaseDocument document, Execute execute);
    const std::string& Current() const { return mCurrent; }
    const PhaseDocument& Document() const { return mDocument; }
    bool EmitSignal(const std::string& signal);
    void EnemyDefeated();

private:
    void Transition(std::string next);
    PhaseDocument mDocument;
    Execute mExecute;
    std::string mCurrent;
    int mDefeated = 0;
    bool mTransitioning = false;
};

} // namespace toy::kit
