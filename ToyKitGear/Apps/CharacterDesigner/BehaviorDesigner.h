#pragma once
#include "../Common/EventPanel.h"
#include "Project.h"
#include "PresetLibrary.h"
#include "KitCharacter/Behavior/StateMachinePresets.h"
#include "ParametersPanel.h"
#include "StateGraphView.h"
#include "BehaviorLua.h"
#include <functional>

namespace character_designer
{
using toy::kit::gear::Label;

// 無効状態でも理由を読めるようにする。
void BehaviorTip(const char* text);
inline constexpr auto StructureTip = "C++ defines this structure. Edit states, transitions and agents in RegisterStates or Configure.";

// 新規キャラクターと既存キャラクターの両方で同じ選択肢とプレビューを使う。
const toy::kit::StateMachineOption* DefaultMachine(CharacterRole role);

void MachinePicker(const CharacterDesc& actor, const toy::kit::StateMachineOption*& selected);

// The character and the definition have independent save boundaries. The test
// character is only a viewport choice and never enters the definition JSON.
class BehaviorDesigner
{
    toy::kit::gear::EventPanel eventPanel;
    rt::StateGraph draft;
    bool nativeSource{};
    bool creating{};
    const toy::kit::StateMachineOption* selectedPreset{};
    rt::StateGraph saved;
    std::string stateID, message, operationError;

    static void ErrorText(const std::string& text);
    BehaviorDraft edits;
    // フレームごとに作る Resolver も、同じ編集対象の間は定義を共有する。
    std::shared_ptr<rt::CharacterDefinitions> definitions{std::make_shared<rt::CharacterDefinitions>()};
    std::string script, source;
    std::string copyName;
    BehaviorLua editor;
    int selected{};
    bool editingAgent{};
    std::string luaName, filter;
    PresetLibrary library;
    bool closeNewLua{};
    std::size_t templateIndex{};
    BehaviorDraft::Spec newSpec;
    std::string parameterName;
    float parameterValue{};

    bool Changed() const { return !saved.id.empty() && draft != saved; }

    static void Choose(const char* label, std::string& value, const std::vector<std::string>& items);

    enum class Mode { Inspector, Graph, Code };
    Mode mode{Mode::Inspector};
    bool renaming{};
    bool showReference{};
    bool resetScroll{};
    float inspectorScroll{};
    bool CanEditCode(const rt::CharacterRegistry& registry) const;

    void Switch(Mode next);

    void Modes(const rt::CharacterRegistry& registry);

    enum class Kind { Preset, Native, Lua };
    Kind kind{Kind::Preset};
    std::string browsing;
    std::string fromNode, linkCondition;
    rt::TransitionTrigger linkTrigger{rt::TransitionTrigger::Condition};
    void Graph(const CharacterDesc& actor, const rt::CharacterRegistry& registry, bool narrow, float footer);

    // Inspector と Graph で同じ条件の表現を編集する。
    void Trigger(const CharacterDesc& actor, std::string& name, rt::TransitionTrigger& trigger, const std::vector<std::string>& conditions);

    void Connect(const CharacterDesc& actor, const rt::CharacterRegistry& registry);

    // グラフ上の状態を選択し、状態名と対応する振る舞いの編集を下書きに反映する。
    void States(const CharacterDesc& actor);

    void Parameters(const rt::CharacterRegistry::BehaviorSpec& spec);

    void StateParameters(const rt::CharacterRegistry& registry, const CharacterDesc& actor);

    static void ActionBindings(const rt::CharacterRegistry& registry, const rt::CharacterRegistry::BehaviorSpec& spec,
                               CharacterRole role, toy::kit::character::StateDefinition& row);

    // 選択状態に割り当てた実装を調べ、その振る舞いで利用できる引数やアクションを編集する。
    void Inspector(const Project& project, const rt::CharacterResolver& resolver, const CharacterDesc& actor);

    void ResetNewLua();

    void NewLua(const Project& project, const rt::CharacterRegistry& registry, CharacterRole role);

    void Reference(const rt::CharacterRegistry& registry, const CharacterDesc& actor);

    void ReferenceContents(const rt::CharacterRegistry& registry, const CharacterDesc& actor);

    void Rules(const CharacterDesc& actor, const rt::CharacterRegistry& registry);

    void Code(const rt::CharacterResolver& resolver, const CharacterDesc& character);

    void Save(const Project& project, BehaviorIndex& index, CharacterDesc& character,
              const std::filesystem::path& file, const std::optional<CharacterDesc>& baseline);

public:
    void EventDefinitions(const Project& project) { eventPanel.Draw(project); }
    void ReportError(const std::string& text) { operationError = text; }
    const BehaviorDraft& Edits() const { return edits; }
    bool Dirty() const { return creating || !edits.scripts.empty() || Changed(); }
    void Open(const rt::StateGraph& d, bool native = false);
    void PreviewCode(const Project& project, const CharacterDesc& character);

    // 選択中のキャラクターに対して、状態グラフと各状態で使う振る舞いを同じ下書き上で編集する。
    void Draw(const Project& project, BehaviorIndex& index, CharacterDesc& character,
              bool* inlineVisible, const std::function<void(const CharacterDesc&, const rt::StateGraph&)>& preview,
              const std::filesystem::path& opened = {},
              const std::optional<CharacterDesc>& baseline = {}, std::function<void()> remember = {}, std::string validation = {});
};
} // namespace character_designer
