#pragma once
#include "KitBehavior/Agent.h"
#include "KitCharacter/CharacterFactory.h"
#include <functional>
#include <map>
#include <set>

namespace toy::kit::runtime {

enum class Operation { Change, Push, Pop, Reset };
struct Transition
{
    Operation operation;
    std::string to;
};

enum class Phase { Enter, Suspend, Resume, Exit };

// One instance per state. Suspended states keep their local data and clocks.
class CharacterStateMachine
{
public:
    using Notify = std::function<void(const std::string&, Phase)>;
    void Start(std::string initial, std::set<std::string> ids, Notify notify);
    bool Apply(const Transition& transition);
    void Advance(float dt) { frames.back().elapsed += dt; }
    void Stop();
    const std::string& Current() const { return frames.back().id; }
    float Elapsed() const { return frames.back().elapsed; }
    size_t Depth() const { return frames.size(); }
private:
    struct Frame { std::string id; float elapsed = 0; };
    std::vector<Frame> frames;
    std::set<std::string> states;
    Notify notify;
};

struct Observation
{
    const Character& body;
    const Prefab* target;
    float elapsed;
};

using Condition = std::function<bool(const Observation&)>;
struct Rule
{
    std::string from;
    Condition when;
    Transition request;
};

class RuleBasedAgent
{
public:
    std::vector<Rule> rules;
    std::optional<Transition> Decide(const std::string& current, const Observation& info) const;
};

enum class ActionResult { Started, Unavailable, Rejected };
struct ActionRequest
{
    std::string id;
    const InputState* input = nullptr;
    const Prefab* target = nullptr;
};
using Action = std::function<bool(Character&, const ActionRequest&)>;

class ActionController
{
public:
    std::map<std::string, Action> actions;
    ActionResult Request(Character& body, const ActionRequest& request) const;
};

struct Context
{
    Character& body;
    TargetHandle target;
    const ActionController& controller;
    float elapsed = 0;
    ActionResult Request(const std::string& id, const InputState* input = nullptr) const
    {
        return controller.Request(body, {id, input, target.Resolve()});
    }
};

class Behavior : public IBehavior
{
public:
    virtual void Lifecycle(Context&, Phase) {}
    virtual void Input(Context&, const InputState&) {}
    virtual void Tick(Context&, float) {}
};

struct Registry
{
    struct Entry
    {
        std::vector<std::string> requiredActions;
        std::function<std::unique_ptr<Behavior>()> create;
    };
    std::map<std::string, Entry> behaviors;
    std::map<std::string, Condition> conditions;
    std::map<std::string, Action> actions;
};

class CharacterRuntime final : public IAgent
{
public:
    CharacterRuntime(Application* app, const character::CharacterData& data, const AgentPlacement& placement,
                     Prefab* target, Registry registry);
    ~CharacterRuntime() override { Stop(); }
    void Update(float dt) override;
    void ProcessInput(const InputState&) override;
    void Stop() override { machine.Stop(); }
    Character& GetBody() override { return body; }
    const Character& GetBody() const override { return body; }
    Behavior* GetBehavior() override;
    const Behavior* GetBehavior() const override;
    const CharacterStateMachine& Machine() const { return machine; }
private:
    Character body;
    ActionController controller;
    Context context;
    RuleBasedAgent agent;
    std::map<std::string, std::unique_ptr<Behavior>> behaviors;
    CharacterStateMachine machine;
};
} // namespace toy::kit::runtime
