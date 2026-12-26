#pragma once
#include "KitCore/DefinitionPaths.h"
#include "KitProjectile/ProjectileDesc.h"
#include <map>

namespace toy { class Application; }

namespace toy::kit {

class ProjectileDocument
{
public:
    using Scripts = std::map<std::string, std::string>;
    enum class Update { Unchanged, Accepted, Conflict };

    static std::filesystem::path Destination(const DefinitionPaths& paths, const std::string& id);
    static std::vector<std::string> ListScripts(const DefinitionPaths& paths);
    static void ValidateImpact(Application& app, const ProjectileDesc& desc);
    static void ValidateAssets(Application& app, const ProjectileDesc& desc);

    ProjectileAsset Open(const DefinitionPaths& paths, const std::filesystem::path& file);
    const std::filesystem::path& File() const { return opened; }
    bool Dirty(const ProjectileAsset& asset) const { return asset != baseline; }
    bool HasOriginal(const std::string& name) const { return originals.contains(name); }
    std::string SelectScript(const DefinitionPaths& paths, const std::string& name);
    Update AcceptScript(ProjectileAsset& asset, const std::string& name, const std::string& source);

    // 別名保存時は既存の Lua を複製する。共有を選んだ場合は元の参照を維持する。
    // 成功時のみ編集値と基準を更新し、他のタブに通知する Lua の変更を返す。
    Scripts Save(const DefinitionPaths& paths, const std::filesystem::path& file, ProjectileAsset& asset, bool shareLua = false);

private:
    std::filesystem::path opened;
    ProjectileAsset baseline;
    Scripts originals;
};

} // namespace toy::kit
