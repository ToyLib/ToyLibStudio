#include "ToyLib.h"
#include "FieldScene.h"

namespace onitaiji {

void FieldScene::ProcessInput(const toy::InputState& input)
{
    if (input.Pressed(toy::Button::X) && !input.Down(toy::Button::L2) && OpenMenu("MainMenu")) return;
    IScene::ProcessInput(input);
}

void FieldScene::SpawnCharacters()
{
    mPlayer = SpawnLayoutPlayer({}, {.requiresCombat = true});
    if (!mPlayer)
    {
        EmitSignal("OniTaiji.PlayerSpawnFailed");
        return;
    }
    if (GetSceneLayoutDesc()->debugDraw) mPlayer->EnableSensorDebugLines();
}

void FieldScene::UnloadScene()
{
    if (const auto* layout = GetSceneLayoutDesc(); layout && layout->debugDraw) toy::DebugDraw::Clear();
}

// 原点を通る基準線を描き直す。
void FieldScene::Update(float /*deltaTime*/)
{
    if (!mPlayer || !GetSceneLayoutDesc()->debugDraw)
    {
        return;
    }

    // 地面付近と高さ 5 の二段に、原点を通る X・Z 方向の基準線を描く。
    toy::DebugDraw::Clear();
    toy::DebugDraw::Ray(Vector3(0, 0, -100), Vector3::UnitZ, 200.0f);
    toy::DebugDraw::Ray(Vector3(0, 5, -100), Vector3::UnitZ, 200.0f);
    toy::DebugDraw::Ray(Vector3(-100, 0, 0), Vector3::UnitX, 200.0f);
    toy::DebugDraw::Ray(Vector3(-100, 5, 0), Vector3::UnitX, 200.0f);
}

} // namespace onitaiji
