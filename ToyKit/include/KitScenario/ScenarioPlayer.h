#pragma once
#include "KitCore/DefinitionPaths.h"
#include "KitEvent/EventDesc.h"

#include <array>
#include <optional>
#include <filesystem>
#include <functional>
#include <utility>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace toy { class MessageBoxActor; }

namespace toy::kit {

class EventBus;
struct ScenarioRoute
{
    bool operator==(const ScenarioRoute&) const = default;
    std::string next;
    std::optional<EventEmissionDesc> emission;
};

struct ScenarioCamera
{
    bool operator==(const ScenarioCamera&) const = default;
    std::string position; // MarkerDesc ID
    std::string actor;    // シーンが割り当てる演者 ID
    std::string marker;   // CharacterMarker ID（省略時は演者の原点）
    std::array<float, 3> offset {};
    float duration = 0.f;
};

struct ScenarioLine
{
    bool operator==(const ScenarioLine&) const = default;
    std::string speaker;
    std::string text;
    std::vector<std::string> choices;
    // 通常行は 1 件、選択肢付きなら表示順に 1 件ずつ。
    std::vector<ScenarioRoute> routes;

    std::optional<ScenarioCamera> camera;
    std::optional<std::string> environment; // 未指定なら前の環境を維持
    int defaultChoice = 0;
    std::string Message() const;
};

struct ScenarioDesc
{
    std::string eventID;
    std::string start;
    std::map<std::string, ScenarioLine> lines;
    void Validate() const;
};

// ファイルの並びと配置を保持し、再生時に ID で引ける定義に変換する。
struct ScenarioNode : ScenarioLine
{
    std::string id;
    std::optional<std::array<float, 2>> editorPos;
    bool operator==(const ScenarioNode&) const = default;
};

struct ScenarioDocument
{
    std::string eventID, start;
    std::vector<ScenarioNode> nodes;
    bool operator==(const ScenarioDocument&) const = default;
    ScenarioDesc Build() const;
    int Find(const std::string& id) const;
    int Add();
    void Rename(int index, const std::string& id);
    void Remove(int index);
    void AddChoice(int index);
    void MoveChoiceUp(int index, int choice);
    void RemoveChoice(int index, int choice);
};

ScenarioDocument ParseScenarioDocument(const std::string& json);
std::string ScenarioJson(const ScenarioDocument& document);
ScenarioDesc ParseScenario(const std::string& json);
ScenarioDesc LoadScenario(const std::filesystem::path& file);

struct ScenarioEntry
{
    std::filesystem::path file;
    std::string id, error;
};
std::vector<ScenarioEntry> ScanScenarios(const std::filesystem::path& directory);
// 定義データ/Scenarios 以下を再帰的に読み込み、ファイル名と独立した ID で参照する。
class ScenarioCatalog
{
public:
    static ScenarioCatalog Scan(const std::filesystem::path& directory);
    const auto& Files() const { return mFiles; }
    std::map<std::string,ScenarioDesc> TakeDefinitions() && { return std::move(mEntries); }
    void Load(const DefinitionPaths& paths);
    bool Contains(const std::string& id) const { return mEntries.contains(id); }
    const ScenarioDesc& Get(const std::string& eventID) const;

private:
    std::vector<ScenarioEntry> mFiles;
    std::map<std::string, ScenarioDesc> mEntries;
};

// シーンが所有し、再生中は選択肢リストを接続したボックスと共に生存させる。
class ScenarioPlayer
{
public:
    ScenarioPlayer() = default;
    ScenarioPlayer(const ScenarioPlayer&) = delete;
    ScenarioPlayer& operator=(const ScenarioPlayer&) = delete;

    using OnEnd = std::function<void()>;
    using Defer = std::function<void(OnEnd)>;
    using OnCamera = std::function<void(const ScenarioCamera&)>;
    using OnEnvironment = std::function<bool(const std::string&)>;
    // 通常行は 0、選択肢は選択した行番号を返す。古い行の通知は無効になる。
    using Decide = std::function<void(int)>;
    using Present = std::function<void(const ScenarioLine&, Decide)>;
    static Present MessageBox(toy::MessageBoxActor& box);
    void Play(EventBus& bus, Present present, ScenarioDesc scenario, OnEnd onEnd,
              OnCamera onCamera = {}, OnEnvironment onEnvironment = {}, Defer defer = {});
    // 決定通知を無効化する。画面を閉じる場合はこの後に Close() を呼ぶ。
    void Cancel();
    bool IsWaiting() const { return mPending != nullptr; }
    void Play(EventBus& bus, toy::MessageBoxActor& box, ScenarioDesc scenario, OnEnd onEnd,
              OnCamera onCamera = {}, OnEnvironment onEnvironment = {});

private:
    void Show(const std::string& id);
    void Advance(const ScenarioRoute& route);

    ScenarioDesc mScenario;
    Present mPresent;
    std::shared_ptr<Decide> mPending;
    std::function<void(const ScenarioRoute&)> mOnEnd;
    OnCamera mOnCamera;
    OnEnvironment mOnEnvironment;
};

} // namespace toy::kit
