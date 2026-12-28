#include "KitScene/SceneEditingSession.h"
#include "KitScene/IScene.h"
#include <algorithm>
#include <stdexcept>

namespace toy::kit {

EnvironmentDocuments::EnvironmentDocuments(EnvironmentPresetCache& cache, EnvironmentDocument initial)
    : mCache(cache)
{
    if (initial.PresetID() != "Default")
    {
        throw std::invalid_argument("Expected default environment");
    }
    Store(std::move(initial));
}

void EnvironmentDocuments::Store(EnvironmentDocument document)
{
    const auto id = document.PresetID();
    mCache.Store(id, document.Settings());
    mDocuments.erase(id);
    mDocuments.emplace(id, std::move(document));
}

void EnvironmentDocuments::Commit(EnvironmentDocument document)
{
    const auto id = document.PresetID();
    Store(std::move(document));
    mCache.Select(id);
}

bool EnvironmentDocuments::Open(const std::string& path)
{
    auto next = Current();
    if (!next.Open(path))
    {
        return false;
    }
    Commit(std::move(next));
    return true;
}

bool EnvironmentDocuments::OpenPreset(const std::string& id)
{
    if (!Current().SupportsPresets() || id.empty())
    {
        return false;
    }
    if (id == "Default")
    {
        const auto& path = mDocuments.at(id).Path();
        return path.empty() ? mCache.Select(id) : Open(path);
    }
    auto next = Current();
    const auto ids = next.Presets();
    if (std::find(ids.begin(), ids.end(), id) == ids.end() || !next.LoadNamedPreset(id))
    {
        return false;
    }
    Commit(std::move(next));
    return true;
}

bool EnvironmentDocuments::Reload()
{
    auto next = Current();
    if (!next.Reload())
    {
        return false;
    }
    Commit(std::move(next));
    return true;
}

bool EnvironmentDocuments::Save(const EnvironmentDesc& settings)
{
    auto next = Current();
    if (!next.Save(settings))
    {
        return false;
    }
    Commit(std::move(next));
    return true;
}

bool EnvironmentDocuments::SaveAs(const std::string& path, const EnvironmentDesc& settings, bool useAsCurrent)
{
    auto next = Current();
    if (!next.SaveAs(path, settings))
    {
        return false;
    }
    if (useAsCurrent)
    {
        Commit(std::move(next));
    }
    else if (!next.PresetID().empty() && next.PresetID() != mCache.PresetID())
    {
        Store(std::move(next));
    }
    return true;
}

bool EnvironmentDocuments::Create(const std::string& id, const EnvironmentDesc& settings)
{
    auto next = Current();
    if (!next.CreatePreset(id, settings))
    {
        return false;
    }
    Commit(std::move(next));
    return true;
}

EnvironmentEditing::EnvironmentEditing(SceneEnvironment& environment, EnvironmentDocument initial)
    : mEnvironment(environment), mDocuments(environment.IsCodeDefined() ? throw std::logic_error("Cannot edit a C++ environment")
                                                  : environment.mPresets, std::move(initial))
{
    if (!Document().Path().empty())
    {
        Reset();
    }
}

bool EnvironmentEditing::Open(const std::string& path)
{
    if (!mDocuments.Open(path))
    {
        return false;
    }
    Reset();
    return true;
}

bool EnvironmentEditing::OpenPresetForEditing(const std::string& id)
{
    if (!Document().SupportsPresets() || id.empty())
    {
        return false;
    }
    if (id == Document().PresetID())
    {
        return true;
    }
    if (!mDocuments.OpenPreset(id))
    {
        return false;
    }
    Reset();
    return true;
}

bool EnvironmentEditing::ReloadCurrentPreset()
{
    if (!mDocuments.Reload())
    {
        return false;
    }
    Reset();
    return true;
}

void SceneEditingSession::Clear()
{
    mEnvironment.reset();
    mLayout.reset();
    mAudio = SceneAudioDocument{};
}

void SceneEditingSession::BindEnvironment(SceneEnvironment& environment, EnvironmentDocument initial)
{
    mEnvironment.emplace(environment, std::move(initial));
}

void SceneEditingSession::InstallPresets(std::vector<EnvironmentDocument> presets)
{
    auto& editing = Environment();
    for (auto& document : presets)
    {
        editing.mDocuments.Store(std::move(document));
    }
}

EnvironmentEditing& SceneEditingSession::Environment()
{
    if (!mEnvironment)
    {
        if (!mScene.GetApp())
        {
            throw std::logic_error("Scene is not initialized");
        }
        auto& environment = mScene.EnsureEnvironment();
        BindEnvironment(environment, EnvironmentDocument(mScene.Paths(),
                                                         mScene.GetSceneID(), environment.Runtime().Settings()));
    }
    return *mEnvironment;
}

void SceneEditingSession::BindAudio(SceneAudioDocument document)
{
    mAudio = std::move(document);
    mScene.mAudio.Apply(mScene.GetApp()->GetAudioSystem(), mAudio.Settings());
}

bool SceneEditingSession::SaveAudioAs(const std::string& logicalPath, const SceneAudioDesc& settings)
{
    if (!mScene.GetApp() || mScene.HasCodeAudio())
    {
        return false;
    }
    const auto& paths = mScene.Paths();
    const auto file = paths.SceneDestination(
        logicalPath, DefinitionPaths::SceneFile::Audio);
    if (file.empty())
    {
        return false;
    }
    if (file.string() != mAudio.Path())
    {
        return SceneAudioDocument::SaveAs(paths, file.string(), settings);
    }
    return !std::filesystem::exists(file) && SaveAudio(settings);
}

bool SceneEditingSession::ReloadAudioDocument()
{
    if (!mScene.GetApp() || mScene.HasCodeAudio() || !mAudio.Reload(mScene.Paths()))
    {
        return false;
    }
    mScene.mAudio.Apply(mScene.GetApp()->GetAudioSystem(), mAudio.Settings());
    return true;
}

bool SceneEditingSession::SaveAudio(const SceneAudioDesc& settings)
{
    if (!mScene.GetApp() || mScene.HasCodeAudio() || !mAudio.Save(mScene.Paths(), settings))
    {
        return false;
    }
    mScene.mAudio.Apply(mScene.GetApp()->GetAudioSystem(), mAudio.Settings());
    return true;
}

} // namespace toy::kit
