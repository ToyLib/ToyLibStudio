#pragma once

#include "KitScene/IScene.h"

namespace onitaiji {

// 開始確認を受け付ける。選択結果は Start シグナルで GameFlow に渡す。
class TitleScene : public toy::kit::IScene
{
public:
    static constexpr auto SceneID = "Title";
    // ゲーム開始時やタイトルに戻るときの遷移先 ID を返す。
    const char* GetSceneID() const override { return SceneID; }

    bool AllowsPause() const override { return false; }
};

} // namespace onitaiji
