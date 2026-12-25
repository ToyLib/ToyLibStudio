#pragma once

#include <array>
#include <filesystem>
#include <utility>
#include <map>
#include <string>
#include <vector>

namespace toy::kit {

// フェーズの未指定の配置は Inactive / Absent として扱う。
enum class SpawnerState { Active, Paused, Inactive, Once };
enum class NPCState { Present, Absent };

// JSON と Designer は同じ状態名と列挙値を使用する。
inline constexpr std::array SpawnerStates{
    std::pair{"Active", SpawnerState::Active}, std::pair{"Paused", SpawnerState::Paused},
    std::pair{"Inactive", SpawnerState::Inactive}, std::pair{"Once", SpawnerState::Once}
};
inline constexpr std::array NPCStates{
    std::pair{"Present", NPCState::Present}, std::pair{"Absent", NPCState::Absent}
};

struct PhaseTalk
{
    std::string target; // Layout の NPC の targetId。会話中の役名にも使う。
    std::string scenario, playerRole, prompt;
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
    int defeatCount = 0; // 0 のときは撃破数による遷移なし
    std::string defeatTarget;
};

struct PhaseDocument
{
    std::string initial;
    std::map<std::string, PhaseDefinition> phases;
    void Validate() const;
    // 配置が確定してから、スポナーの id と NPC の targetId を照合する。
    void ValidateTargets(const std::vector<std::string>& spawnerIds, const std::vector<std::string>& npcIds) const;
};

// Phases.json の全遷移先を検査してから返す。
PhaseDocument ParsePhases(const std::string& json);
PhaseDocument ReadPhases(const std::filesystem::path& file);

} // namespace toy::kit
