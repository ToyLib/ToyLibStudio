#pragma once

#include "Engine/Core/Actor.h"

namespace toy
{

// デバッグ用の線分をシーンに描画するための Actor。描画項目の収集は DebugDrawComponent が担当する。
// デバッグ線を通常の 3D 描画に参加させるため、生成時に DebugDrawComponent を取り付ける。
class DebugDrawActor : public Actor
{
public:
    explicit DebugDrawActor(Application* app);
};

} // namespace toy
