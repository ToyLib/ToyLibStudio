#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace toy::kit {

enum class SpawnerState { Active, Paused, Inactive, Once };
enum class NPCState { Present, Absent };

struct PhaseTalk
{
    std::string target, scenario, playerRole, prompt;
    float radius = 2.f;
    bool requireGrounded = false;
};

struct PhaseDefinition
{
    std::map<std::string, SpawnerState> spawners;
    std::map<std::string, NPCState> npcs;
    SpawnerState Spawner(const std::string& id) const;
    bool Present(const std::string& id) const;
    std::vector<PhaseTalk> events;
    std::map<std::string, std::string> signals;
    int defeatCount = 0;
    std::string defeatTarget;
};

struct PhaseDocument
{
    std::string initial;
    std::map<std::string, PhaseDefinition> phases;
    void Validate() const;
    void ValidateTargets(const std::vector<std::string>& spawnerIds, const std::vector<std::string>& npcIds) const;
};

// Phases.json の全遷移先を検査してから返す。
PhaseDocument ParsePhases(const std::string& json);
PhaseDocument ReadPhases(const std::filesystem::path& file);

class PhaseController
{
public:
    void Start(PhaseDocument document);
    const PhaseDefinition* State() const { return mCurrent.empty() ? nullptr : &mDocument.phases.at(mCurrent); }
    const std::string& Current() const { return mCurrent; }
    const PhaseDocument& Document() const { return mDocument; }
    bool EmitSignal(const std::string& signal);
    void EnemyDefeated();

private:
    void Transition(std::string next);
    PhaseDocument mDocument;
    std::string mCurrent;
    int mDefeated = 0;
};

} // namespace toy::kit
