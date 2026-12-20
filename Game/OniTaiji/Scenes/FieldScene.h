#pragma once

#include "FieldSceneBase.h"

namespace onitaiji {

// 草原の会話・鏡面と水面用のキャプチャ・雪原への移動メニューを設定する。
class FieldScene : public FieldSceneBase
{
public:
    static constexpr auto SceneID = "Field";
    const char* GetSceneID() const override { return SceneID; }
    void Update(float deltaTime) override;
    std::vector<toy::kit::PauseMenuItem> GetPauseMenuItems() override;

protected:
    void DefineWorld() override;
    void OnLayoutLoaded() override;
};

} // namespace onitaiji
