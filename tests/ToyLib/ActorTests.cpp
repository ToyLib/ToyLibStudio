#include "TestSupport.h"
#include "ToyLib.h"
#include <string>

namespace tests {
namespace {

struct Recorder : toy::Component
{
    Recorder(toy::Actor* owner, int order, std::string& log, char id)
        : Component(owner, order), log(log), id(id) {}
    std::string& log;
    char id;
    void OnInput(const toy::InputState&) override { log += id; }
    void OnUpdate(float) override { log += id; }
    void OnTransformChanged() override { log += 't'; }
};

struct Probe : toy::Actor
{
    using Actor::Actor;
    std::string log;
    bool destroy = false;
    void OnInput(const toy::InputState&) override { log += 'i'; }
    void OnUpdate(float) override
    {
        log += 'u';
        if (destroy)
        {
            DestroyActor();
        }
    }
};

void OrderAndLifetime()
{
    toy::Application app;
    auto* actors = app.GetActorManager();
    auto* a = actors->Create<Probe>();
    a->CreateComponent<Recorder>(20, a->log, 'c');
    a->CreateComponent<Recorder>(10, a->log, 'a');
    a->CreateComponent<Recorder>(10, a->log, 'b');
    actors->ProcessInput({}, false);
    actors->Update(0, false);
    CHECK(a->log == "abciuabcttt");
    a->log.clear();
    const auto handle = a->GetHandle();
    const auto snapshot = actors->Inspect();
    a->destroy = true;
    actors->Update(0, false);
    CHECK(!handle.Resolve());
    CHECK(a->log == "u");
    a->SetState(toy::Actor::State::Active);
    CHECK(a->GetState() == toy::Actor::State::Dead && !a->GetHandle().Resolve());
    actors->Finalize();
    CHECK(actors->GetCount() == 0);
    CHECK(actors->Inspect().empty());
    CHECK(snapshot.size() == 1 && snapshot[0].type == typeid(Probe));
    CHECK(snapshot[0].components.size() == 3);
    CHECK(snapshot[0].components[0].order == 10 && snapshot[0].components[2].order == 20);
}

void DestroyDuringDispatch()
{
    struct Killer : toy::Component
    {
        using Component::Component;
        void OnInput(const toy::InputState&) override { GetOwner()->DestroyActor(); }
        void OnUpdate(float) override { GetOwner()->DestroyActor(); }
    };
    toy::Application app;
    auto* actors = app.GetActorManager();
    auto* first = actors->Create<Probe>();
    first->CreateComponent<Killer>(1);
    first->CreateComponent<Recorder>(2, first->log, 'a');
    actors->ProcessInput({}, false);
    CHECK(first->log.empty());
    auto* second = actors->Create<Probe>();
    second->CreateComponent<Killer>(1);
    second->CreateComponent<Recorder>(2, second->log, 'b');
    actors->Update(0, false);
    CHECK(second->log == "u");
    actors->Finalize();
    CHECK(actors->GetCount() == 0);
}

void Mutation()
{
    struct Mutator : toy::Component
    {
        using Component::Component;
        Recorder* next = nullptr;
        ~Mutator() override { static_cast<Probe*>(GetOwner())->log += 'd'; }
        void OnTransformChanged() override { GetOwner()->RemoveComponent(this); }
        void OnInput(const toy::InputState&) override
        {
            auto* owner = static_cast<Probe*>(GetOwner());
            owner->RemoveComponent(next);
            owner->CreateComponent<Recorder>(2, owner->log, 'n');
            owner->GetWorldTransform();
            CHECK(!owner->GetComponent<Mutator>());
            owner->log += 'm';
        }
    };
    toy::Application app;
    auto* actors = app.GetActorManager();
    auto* a = actors->Create<Probe>();
    auto* m = a->CreateComponent<Mutator>(1);
    m->next = a->CreateComponent<Recorder>(2, a->log, 'x');
    a->CreateComponent<Recorder>(2, a->log, 'a')->SetTickEnabled(false);
    actors->ProcessInput({}, false);
    CHECK(a->log == "tmdi");
    CHECK(a->GetAllComponents<Recorder>().size() == 2);
    const auto info = actors->Inspect();
    CHECK(!info[0].components[0].tickEnabled && info[0].components[1].tickEnabled);
    actors->Update(0, false);
    CHECK(a->log == "tmdiun");
}

void PoseOnly()
{
    toy::Application app;
    std::string log;
    toy::Actor actor(&app);
    actor.CreateComponent<Recorder>(1, log, 'a');
    const auto before = actor.GetRenderWorldTransform().GetXAxis();
    actor.SetPoseRotation(Quaternion::FromEulerDegrees(Vector3(0, 90, 0)));
    CHECK(actor.GetWorldTransform().GetXAxis() == before);
    CHECK((actor.GetRenderWorldTransform().GetXAxis() - before).LengthSq() > 1.f);
    CHECK(log == "t");
    actor.SetPositionBoundsXZ(Vector3(2,0,3), Vector3(-1,0,-2));
    actor.SetPosition(Vector3(4,5,-6));
    CHECK(actor.GetPosition() == Vector3(2,5,-2));
    actor.SetForward(Vector3::UnitX);
    CHECK((actor.GetForward() - Vector3::UnitX).LengthSq() < .0001f);
}

} // namespace

void RunActorTests()
{
    OrderAndLifetime();
    DestroyDuringDispatch();
    Mutation();
    PoseOnly();
}
} // namespace tests
