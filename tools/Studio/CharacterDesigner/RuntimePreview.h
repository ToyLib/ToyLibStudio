#pragma once
#include "Project.h"
#include "PreviewPlayback.h"
#include "Camera/CameraManager.h"

namespace character_designer {

// One sandbox per test. Use a separate target and the same runtime as Run.
class RuntimePreview final : public PreviewPlayback
{
    toy::CameraManager& cameras;
    toy::CameraHandle previous;
    std::unique_ptr<toy::kit::Character> target;
    std::unique_ptr<rt::CharacterRuntime> actor;
    std::string single;
    bool stepped = false;
public:
    std::string lastAction;
    RuntimePreview(toy::Application& app, const Project& project, const CharacterData& c,
                   rt::BehaviorDefinition draft, const CharacterData& other, Vector3 position, std::string action = {})
        : cameras(*app.GetCameraManager()), previous(cameras.ActiveHandle()), single(std::move(action))
    {
        using namespace toy::kit::character;
        auto registry = rt::Registry::ForProject(project.game, c);
        target = std::make_unique<toy::kit::Character>(&app, MakeNPCDesc(other));
        target->SetPosition(position);
        target->PlayAnimation(other.role == CharacterRole::Player ? other.player.motions.idle : other.motions.idle);
        if (!single.empty())
        {
            struct Trial final : rt::Behavior
            {
                std::string id;
                explicit Trial(std::string name) : id(std::move(name)) {}
                void Lifecycle(rt::Context& ctx, rt::Phase phase) override
                {
                    if (phase == rt::Phase::Enter && id != "ToyKit.Move") ctx.Request(id);
                }
                void Input(rt::Context& ctx, const toy::InputState& input) override
                {
                    if (id == "ToyKit.Move") ctx.Request(id, &input);
                }
            };
            registry.behaviors["Preview.Single"] = {{single}, [id = single](const auto&) {
                return std::make_unique<Trial>(id);
            }};
            draft = {c.behaviorId, "Trial", {{"Trial", "Preview.Single", {}, {}}}, {}};
        }
        for (auto& [id, fn] : registry.actions)
            fn = [this, name = id, apply = std::move(fn)](auto& body, const auto& request) {
                const bool ok = apply(body, request);
                lastAction = name + (ok ? "  /  Started" : "  /  Rejected");
                return ok;
            };
        actor = std::make_unique<rt::CharacterRuntime>(&app, c, toy::kit::AgentPlacement{}, target.get(),
                                                       std::move(registry), &draft);
        Body().SetPositionBoundsXZ(Vector3(-48,0,-48), Vector3(48,0,48));
    }
    ~RuntimePreview()
    {
        actor->Stop();
        cameras.Activate(previous);
        Body().SetCollisionEnabled(false);
        target->SetCollisionEnabled(false);
    }
    toy::kit::Character& Body() const { return actor->GetBody(); }
    const auto& Machine() const { return actor->Machine(); }
    void Update(float dt)
    {
        if (!Advance(dt)) return;
        stepped = false;
        actor->Update(dt);
    }
    void ProcessInput(const toy::InputState& input)
    {
        if (Mode() == toy::SimulationMode::Paused) return;
        if (Mode() == toy::SimulationMode::Step && std::exchange(stepped, true)) return;
        actor->ProcessInput(input);
    }
    void MoveTarget(Vector3 p) { target->SetPosition(p); }
    Vector3 TargetPosition() const { return target->GetPosition(); }
    bool HasTarget() const { return target->IsActive(); }
};
} // namespace character_designer
