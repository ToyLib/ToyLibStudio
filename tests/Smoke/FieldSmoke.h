#pragma once

#include "ToyKit.h"

namespace smoke {

struct Field final : toy::kit::IScene
{
    using IScene::OnEnemySpawned;
    using IScene::UseFixedCamera;
    using IScene::UseSceneRendering;
    using IScene::CreateActor;
    toy::kit::Character* hero = nullptr;

    Field() : IScene("FieldSmoke") {}

    void ConfigureCapture(toy::kit::SceneCaptureDesc& capture) override
    {
        if (capture.id == "FieldMirror") capture.camera.width = 256;
    }

    void SpawnCharacters() override { hero = SpawnLayoutPlayer("Momotaro", {}); }
};

} // namespace smoke
