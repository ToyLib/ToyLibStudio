#pragma once
#include "KitGameplay/Interaction/InteractionSpec.h"
#include "KitScene/Environment/WeatherNames.h"
#include "KitScene/Audio/SceneAudioDesc.h"
#include "KitEvent/EventRegistry.h"

#include <array>
#include <functional>
#include <optional>
#include <utility>
#include <map>
#include <string>
#include <vector>

namespace toy::kit {
struct ScenarioDesc;
// C++ 登録、ファイル、ツールの作業中データなど、ID の解決方法は呼び出し側で選べる。
using ScenarioResolver = std::function<ScenarioDesc(const std::string&)>;

// フェーズの未指定の配置は Inactive / Absent として扱う。
enum class SpawnerState { Active, Paused, Inactive, Once, ExitStage };
enum class NPCState { Present, Absent, ExitStage };

// JSON と Designer は同じ状態名と列挙値を使用する。
inline constexpr std::array SpawnerStates{
    std::pair{"Active", SpawnerState::Active}, std::pair{"Paused", SpawnerState::Paused},
    std::pair{"Inactive", SpawnerState::Inactive}, std::pair{"Once", SpawnerState::Once},
    std::pair{"ExitStage", SpawnerState::ExitStage}
};
inline constexpr std::array NPCStates{
    std::pair{"Present", NPCState::Present}, std::pair{"Absent", NPCState::Absent},
    std::pair{"ExitStage", NPCState::ExitStage}
};

struct PhaseScenario
{
    bool operator==(const PhaseScenario&) const = default;
    std::string target; // Interaction の配置 ID。PhaseStart は空。
    std::string scenario;
    std::string playerRole{"Player"};
    std::string signal{Events::Interaction::Activated};
    // 値があれば NPC 会話ではなく、フェーズに入るたび一度だけ再生する。
    std::optional<float> startDelay{std::nullopt};
    // Scene Slot の検証と配置条件を実行時と参照検索で共有する。
    EventFilter SlotFilter() const;
};

struct ProgressCondition
{
    enum class Source { ProgressKey, Objective };
    enum class Comparison { Equal, NotEqual, AtLeast, AtMost, Set, Unset };
    std::string key;
    Comparison comparison{Comparison::AtLeast};
    int value{};
    Source source{Source::ProgressKey};
    bool IsObjective() const { return source == Source::Objective; }
    bool operator==(const ProgressCondition&) const = default;
    bool Matches(int actual) const;
};

struct PhaseTransition
{
    bool operator==(const PhaseTransition&) const = default;
    std::string next;
    EventFilter when;
    std::string objective{};
    std::string spawner{};
    std::string afterCut{};
    std::vector<ProgressCondition> conditions{};
    bool matchAny{};
};

struct PhaseTime
{
    bool operator==(const PhaseTime&) const = default;
    int hour{12};
    int minute{};
    float duration{};
};

// フェーズ開始からの秒数で指定する。タイトルがあれば黒地の中央に表示する。
struct PhaseScreen
{
    bool operator==(const PhaseScreen&) const = default;
    float fadeOut{};
    float blackout{};
    float fadeIn{};
    float hold{};
    std::string title{};
    int fontSize{52};
    std::array<float, 3> color{1.f, 1.f, 1.f};
};

enum class PhaseType
{
    Gameplay,
    Story,
    Cutscene
};

inline constexpr std::array kPhaseTypeNames{"Gameplay", "Story", "Cutscene"};

struct PhaseDefinition
{
    bool operator==(const PhaseDefinition&) const = default;
    std::map<std::string, SpawnerState> spawners;
    std::map<std::string, NPCState> npcs;
    SpawnerState Spawner(const std::string& id) const;
    std::map<std::string, bool> interactions;
    bool CanConfigureInteraction(const std::string& target, const std::string& objectType) const;
    void SetInteractionEnabled(const std::string& target, const InteractionSpec& base, bool enabled,
                               const std::string& type = {});
    bool InteractionEnabled(const std::string& target, const InteractionSpec& base,
                            const std::string& type = {}) const;
    bool Present(const std::string& id) const;
    std::vector<PhaseScenario> events;
    std::vector<PhaseTransition> transitions;
    std::string ScenarioAfterCut(const std::string& cut) const;
    std::optional<PhaseTime> time;
    std::optional<WeatherType> weather;
    // 入場時の天候変更とシーン標準への復帰に使う秒数。
    float weatherFadeSec{};
    PhaseType type{PhaseType::Gameplay};
    std::optional<SceneAudioDesc> bgm;
    std::optional<PhaseScreen> screen;
    void SetState(const std::string& id, SpawnerState state);
    void SetState(const std::string& id, NPCState state);
};

struct PhaseDesc
{
    bool operator==(const PhaseDesc&) const = default;
    std::string initial;
    std::map<std::string, PhaseDefinition> phases;
    // 初期フェーズから遷移をたどった表示順。別の入口や循環も一度ずつ含める。
    std::vector<std::string> ProgressionOrder() const;
    void Rename(std::string from, std::string to);
    void Remove(const std::string& id);
    void Validate() const;
    void ValidateInteractions(const std::map<std::string, InteractionSpec>& placements,
                              const std::map<std::string, std::string>& objectTypes,
                              const std::function<bool(const std::string&)>& hasScenario) const;
    // 配置が確定してから、スポナーの id と NPC の targetId を照合する。
    void ValidateReferences(const std::vector<std::string>& spawnerIds,
                            const std::vector<std::string>& npcIds,
                            const std::function<bool(const std::string&)>& hasScenario) const;
    // フェーズ本体、配置、遷移条件と参照する全台本の発行内容を一括検証する。
    void ValidateDependencies(const EventRegistry& registry,
                              const std::vector<std::string>& spawnerIds,
                              const std::vector<std::string>& npcIds,
                              const ScenarioResolver& resolve) const;
};

} // namespace toy::kit
