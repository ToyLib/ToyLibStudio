#pragma once

#include "json.hpp"
#include "KitScenario/ScenarioPlayer.h"
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace scenario_designer {
namespace fs = std::filesystem;
using Json = nlohmann::json;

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
    void ChangeActor(Json& lookAt, const std::string& id) const;
};

struct Entry
{
    fs::path file;
    std::string id;
    std::string error;
};

std::vector<Entry> Scan(const fs::path& root);

// 全フェーズで共有する配置 ID は Layout.json から取得する。
struct PhaseDraft
{
    fs::path file;
    Json data, baseline;
    std::vector<std::string> npcs, spawners;
    bool missingIDs = false;
    std::vector<std::string> UnknownTargets(const Json& phase, bool enemy) const;
    static void SetState(Json& phase, bool enemy, const std::string& id, const std::string& state);

    void Open(const fs::path& scene);
    void Save(const std::vector<Entry>& scenarios);
    bool Dirty() const { return data != baseline; }
    void Rename(const std::string& from, const std::string& to);
    void Remove(const std::string& id);
};

// 元の JSON を編集し、ランタイムが参照しないフィールドも保存する。
struct Document
{
    fs::path file;
    Json data, baseline;

    void New(const fs::path& root, const std::string& eventID);
    void Open(const fs::path& path);
    void Save();
    bool Dirty() const { return data != baseline; }
    int Find(const std::string& id) const;
    int Add();
    void Rename(int index, const std::string& id);
    void Remove(int index);
    void AddChoice(int index);
    void MoveChoiceUp(int index, int choice);
    void RemoveChoice(int index, int choice);
};

// 編集中のデータを検証したスナップショット。ゲームへの通知は行わない。
class Preview
{
public:
    void Start(const Json& data, const std::string& from = {});
    void Advance(size_t choice = 0);
    void Back();
    void Restart();
    const std::string& Node() const { return history.back(); }
    const toy::kit::ScenarioLine& Line() const { return scenario.lines.at(Node()); }
    bool CanBack() const { return finished || history.size() > 1; }
    bool Finished() const { return finished; }
    const std::string& Signal() const { return signal; }

private:
    toy::kit::ScenarioDesc scenario;
    std::vector<std::string> history;
    bool finished = false;
    std::string signal;
};
} // namespace scenario_designer
