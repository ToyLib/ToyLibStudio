#pragma once
#include "KitCharacter/Behavior/BehaviorIndex.h"

namespace toy::kit::runtime {
struct BehaviorSaveError : std::runtime_error
{
    enum class Reason { CharacterChanged, FixedAssignment, NativeGraph, DynamicAction };
    Reason reason;
    std::string location;

    BehaviorSaveError(Reason cause, const char* message, std::string source = {})
        : std::runtime_error(source + message), reason(cause), location(std::move(source))
    {
    }
};

// 保存前のスクリプトはグラフと一緒に確定する。
struct BehaviorDraft
{
    using Spec = CharacterRegistry::BehaviorSpec;
    std::map<std::string, Spec> scripts;
    std::map<std::string, std::string> originals;
    std::map<std::string, std::vector<std::string>> originalActions;
    void Apply(CharacterRegistry& registry) const;
    std::string Add(const DefinitionPaths& paths, const std::string& name, Spec spec, std::string source);
    std::string Copy(const DefinitionPaths& paths, const std::string& name,
                     const CharacterResolver& resolver, const std::string& id);
    std::string Name(const DefinitionPaths& paths, std::string base) const;
    void Edit(const std::string& id, Spec spec, const std::string& original, const std::string& source);
    void Save(const DefinitionPaths& paths, const EventRegistry& events, CharacterDesc& actor, StateGraph graph,
              const StateGraph& baseline, const std::string& newGraph = {},
              const std::filesystem::path& characterDirectory = {}, const CharacterDesc* originalCharacter = nullptr,
              std::optional<bool> expectedNative = {}) const;
};

}
