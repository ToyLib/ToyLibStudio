#pragma once
#include "KitEvent/EventDocument.h"
#include <map>
#include <memory>

namespace toy::kit::gear {
// 保存後の編集で遷移先・順番・条件が変わった場合、別の行へ移動しない。
template<class Document>
bool MatchesReference(const EventReference& saved, const Document& current)
{
    for (const auto& ref : CollectEventReferences(current))
    {
        if (ref.node == saved.node && ref.routeIndex == saved.routeIndex &&
            ref.name == saved.name && ref.fields == saved.fields && ref.count == saved.count &&
            ref.use == saved.use && saved.location.ends_with(" / " + ref.location)) return true;
    }
    return false;
}

// 編集中の定義は、保存するまで他の編集画面に公開しない。
class EventCatalog
{
public:
    void Open(const std::filesystem::path& game);
    // 保存やプレビューの直前に、日時が同じ外部変更も検出する。
    const EventRegistry& Refresh(const std::filesystem::path& game);
    void Scan();
    void Save();
    bool Dirty() const { return file.Dirty() && (existed || !file.data.events.empty()); }
    const EventRegistry& Registry() const { return saved; }
    std::vector<EventDesc>& Definitions() { return file.data.events; }
    std::vector<EventReference> references;
    std::vector<std::string> errors;
private:
    std::filesystem::path root;
    EventFile file;
    bool existed = false;
    EventRegistry saved;
};
}
