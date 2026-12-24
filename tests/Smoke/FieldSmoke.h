#pragma once

#include "ToyKit.h"

namespace smoke {

struct Field final : toy::kit::IScene
{
    using IScene::UseFixedCamera;
    toy::kit::Character* hero = nullptr;

    const char* GetSceneID() const override { return "FieldSmoke"; }

    void DefineWorld() override
    {
        RegisterSceneCapture("FieldMirror").camera.width = 256;
        RegisterSceneCapture("FieldWater");
    }

    void SpawnCharacters() override { hero = SpawnLayoutPlayer("Momotaro", {}); }
};

} // namespace smoke
