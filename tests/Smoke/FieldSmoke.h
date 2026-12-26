#pragma once

#include "ToyKit.h"

namespace smoke {

struct Field final : toy::kit::IScene
{
    using IScene::UseFixedCamera;
    toy::kit::Character* hero = nullptr;

    const char* GetSceneID() const override { return "FieldSmoke"; }

    void ConfigureCapture(toy::kit::SceneCaptureDesc& capture) override
    {
        if (capture.id == "FieldMirror") capture.camera.width = 256;
    }

    void SpawnCharacters() override { hero = SpawnLayoutPlayer("Momotaro", {}); }
};

} // namespace smoke
