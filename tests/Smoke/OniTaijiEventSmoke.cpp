#include "Physics/PhysWorld.h"
#include "../../Game/OniTaiji/Entry.h"
#include "../../Game/OniTaiji/src/FieldScene.h"
#include "../../Game/OniTaiji/src/SnowScene.h"
#include "Physics/ColliderComponent.h"
#include "Render/RenderBackendState.h"
#include "TestSupport.h"
#include <iostream>
#include <set>

int main(int argc, char** argv)
{
    using namespace toy::kit;
    toy::RenderBackendState::Get().Set(toy::ParseRenderBackend(argc > 1 ? argv[1] : "VK"));
    game_entry::OniTaiji::Application app;
    CHECK(app.Initialize());
    auto& flow = app.GetGameFlow();
    auto* actors = app.GetActorManager();
    auto* ui = app.GetUIStack();
    // 本編と同じ順に入力、イベント配送、接地判定、UI 更新を進める。
    auto step = [&](toy::InputState input = {}) {
        const bool captured = ui->ProcessInput(input);
        if (!captured) flow.ProcessInput(input);
        flow.Update(.05f);
        if (!ui->IsGamePaused()) app.GetPhysWorld()->Step();
        actors->Update(.05f,ui->IsGamePaused());
        actors->Finalize();
    };
    auto ready = [&] {
        for (int i = 0; i < 120 && !flow.IsSceneReady(); ++i) step();
        CHECK(flow.IsSceneReady());
    };
    ready();
    CHECK(flow.RequestChange("Field"));
    ready();
    auto* field = dynamic_cast<onitaiji::FieldScene*>(flow.CurrentScene());
    CHECK(field && !field->LayoutBlocked());
    const auto* layout = field->GetSceneLayoutDesc();
    CHECK(layout && layout->player);
    auto master = [&]() -> Prefab* {
        for (const auto& npc : layout->npcs)
            if (npc.targetId == "Master")
                if (auto* target = field->FindPreviewTarget(npc.position)) return target->prefab.Resolve();
        return nullptr;
    };
    struct Probe : Prefab { using Prefab::FromActor; };
    auto enemies = [&] {
        std::vector<TargetHandle> result;
        for (auto handle : actors->ActorsWith<toy::ColliderComponent>())
        {
            auto* actor = handle.Resolve();
            if (!actor || !(actor->GetComponent<toy::ColliderComponent>()->GetFlags() & toy::C_ENEMY_TEAM)) continue;
            auto* body = Probe::FromActor(actor);
            if (body && body->IsActive() && !body->IsDefeated()) result.push_back(body->GetTargetHandle());
        }
        return result;
    };
    for (int i = 0; i < 20; ++i) step();
    std::set<uint64_t> defeated, reported;
    int goSnow = 0;
    auto deaths = flow.GetEventBus().ConnectSlot(Events::Character::Died, [&](const Event& event) {
        CHECK(std::get<std::string>(event.payload.at("role")) == "Enemy");
        CHECK(reported.insert(event.source.instanceId).second);
    });
    auto travel = flow.GetEventBus().ConnectSlot("OniTaiji.GoSnow", [&](const Event&) { ++goSnow; });
    for (int i = 0; i < 10; ++i)
    {
        CHECK(!master());
        auto live = enemies();
        CHECK(!live.empty());
        auto victim = i % 2 ? live.back() : live.front();
        CHECK(defeated.insert(victim.InstanceId()).second);
        victim.Resolve()->ReceiveHit({{"damage",10000}});
        CHECK(victim.Resolve()->IsDefeated());
        step();
        CHECK(reported == defeated);
    }
    step();
    CHECK(master() && master()->IsActive());
    std::set<uint64_t> survivors;
    for (auto enemy : enemies()) survivors.insert(enemy.InstanceId());
    // 両キャンプの再出現間隔（15 秒、8 秒）を超えても新しい個体がいない。
    for (int i = 0; i < 500; ++i)
    {
        step();
        for (auto enemy : enemies()) CHECK(survivors.contains(enemy.InstanceId()));
    }
    auto* target = field->FindPreviewTarget(layout->player->position);
    CHECK(target && target->prefab.Resolve());
    target->prefab.Resolve()->SetPosition(master()->GetPosition());
    for (int i = 0; i < 10; ++i) step();
    auto confirm = [&] { step(toy::InputState::FromPressed({toy::Button::A})); step(); };
    confirm();
    CHECK(dynamic_cast<toy::MessageBoxActor*>(ui->GetTop()));
    bool selected = false;
    for (int i = 0; i < 200 && flow.IsSceneReady(); ++i)
    {
        if (auto* choices = dynamic_cast<toy::ChoiceListActor*>(ui->GetTop()))
        {
            CHECK(choices->GetItemCount() == 2);
            choices->SetSelectedIndex(0);
            selected = true;
            confirm();
        }
        else if (dynamic_cast<toy::MessageBoxActor*>(ui->GetTop())) confirm();
        else step();
    }
    CHECK(selected && goSnow == 1);
    ready();
    CHECK(dynamic_cast<onitaiji::SnowScene*>(flow.CurrentScene()));
    app.Shutdown();
    std::cout << "OniTaiji: 10 defeats, stopped spawning, MasterTalk -> Snow passed\n";
}
