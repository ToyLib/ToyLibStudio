#pragma once

#include "FieldSceneBase.h"

namespace onitaiji {

// 雪原専用の会話とカメラを登録する。プレイヤー生成と HUD は草原と共通。
class SnowScene : public FieldSceneBase
{
public:
    static constexpr auto SceneID = "Snow";
    const char* GetSceneID() const override { return SceneID; }
    void Update(float deltaTime) override;
    std::vector<toy::kit::PauseMenuItem> GetPauseMenuItems() override;

protected:
    void DefineWorld() override;
    void OnLayoutLoaded() override;
};

} // namespace onitaiji
