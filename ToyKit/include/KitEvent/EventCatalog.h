#pragma once
#include "KitCore/Flow/FlowProject.h"
#include <map>
#include <memory>

namespace toy::kit {
// 参照元の所在を保持する。C++ 定義には表示用の出典を付ける。
struct CatalogReference : EventReference
{
    std::filesystem::path file;
    std::string source;
    int line{};
    std::string DisplayLocation() const;
    bool CanNavigate() const
    {
        return !file.empty() && (use == EventUse::SceneTransition ||
            use == EventUse::PhaseTransition || use == EventUse::Scenario);
    }
};

// 編集中の定義は、保存するまで他の編集画面に公開しない。
class EventCatalog
{
public:
    explicit EventCatalog(const DefinitionPaths& projectPaths) : paths(projectPaths) {}
    void Open();
    // 保存やプレビューの直前に、日時が同じ外部変更も検出する。
    const EventRegistry& Refresh();
    void Scan();
    void Save();
    bool Dirty() const { return file.Dirty() && (existed || !file.data.events.empty() || !file.data.progressKeys.empty()); }
    const EventRegistry& Registry() const { return saved; }
    std::vector<EventDesc>& Definitions() { return file.data.events; }
    std::vector<ProgressKeyDesc>& ProgressKeys() { return file.data.progressKeys; }
    EventRegistry Preview() const { return file.data.Build(); }
    std::map<std::string, std::vector<std::string>> progressReferences;
    std::vector<CatalogReference> references;
    std::vector<ScenarioTransition> transitions;
    std::vector<std::string> errors;
private:
    DefinitionPaths paths;
    bool opened{};
    EventFile file;
    bool existed{};
    EventRegistry saved;
};
}
