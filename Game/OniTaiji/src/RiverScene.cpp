#include "RiverScene.h"
#include "KitGameplay/MovementUtil.h"
#include <cmath>

namespace onitaiji
{

void RiverScene::DefineWorld()
{
    RegisterInumaruCast();
}

void RiverScene::BindObjectiveText()
{
    Hud().BindText("Objective", [this]() -> std::string
    {
        return Phases().Current() == "Riverbank" ? "清流　犬丸はじっと川上を見つめている"
                                                : "清流　川辺で待つ犬丸に近づこう";
    });
}

void RiverScene::Update(float dt)
{
    FieldScene::Update(dt);
    // 水面の光だけを下流へ送る。モデル側の繰り返し幅は 12 メートル。
    if (auto* current = PlacedActor("RiverCurrent").Resolve())
    {
        mCurrentOffset = std::fmod(mCurrentOffset + dt * 1.8f, 12.f);
        current->SetPosition(Vector3(mCurrentOffset, 0, 0));
    }
    if (mPlayer && Phases().Current() == "Approach")
    {
        const auto* dog = PlacedPrefab("InumaruCompanion").Resolve();
        if (dog && toy::kit::NearXZ(mPlayer->GetPosition(), dog->GetPosition(), 3.5f))
        {
            EmitSignal("OniTaiji.FoundInumaru");
        }
    }
}

} // namespace onitaiji
