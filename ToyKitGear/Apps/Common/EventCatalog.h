#pragma once
#include "KitEvent/EventDocument.h"
#include <map>
#include <memory>

namespace toy::kit::gear {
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
