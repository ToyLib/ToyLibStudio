#pragma once

#include "KitScene/IScene.h"
#include "ToyLib.h"

namespace onitaiji {

// 開始確認を受け付ける。選択結果は Start シグナルで GameFlow に渡す。
class TitleScene : public toy::kit::IScene
{
public:
    static constexpr auto SceneID = "Title";
    const char* GetSceneID() const override { return SceneID; }

    void ProcessInput(const struct toy::InputState& input) override;

    // タイトル / ストーリー中はポーズメニューを開かない
    bool AllowsPause() const override { return false; }
protected:
    void DefineWorld() override;
private:
    toy::ChoiceListActor* mMenu = nullptr;
};

} // namespace onitaiji
