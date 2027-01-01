#pragma once
#include "KitGameplay/Item/ItemJson.h"

namespace toy::kit {
// 未保存の新規文書では ID を編集できる。保存後は参照元があるため固定。
class ItemDocument
{
public:
    explicit ItemDocument(DefinitionPaths paths) : paths(std::move(paths)) {}
    void Open(const std::string& id);
    void Save(const ItemDesc& draft);
    void Delete();
    bool ChangedOnDisk() const;
    bool IsNew() const { return source.empty(); }
    const ItemDesc& Baseline() const { return baseline; }
    std::filesystem::path Destination(const std::string& id) const;
    std::filesystem::path Logical() const;
    std::vector<std::string> Icons() const;
    std::vector<std::string> References() const;
private:
    DefinitionPaths paths;
    ItemDesc baseline;
    std::string source;
};
} // namespace toy::kit
