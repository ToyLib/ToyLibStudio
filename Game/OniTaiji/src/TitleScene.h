#pragma once

#include "KitScene/IScene.h"
#include "ToyLib.h"

namespace onitaiji {

// 開始確認を受け付ける。選択結果は Start シグナルで GameFlow に渡す。
class TitleScene : public toy::kit::IScene
{
public:
    static constexpr auto SceneID = "Title";
    // ゲーム開始時やタイトルに戻るときの遷移先 ID を返す。
    const char* GetSceneID() const override { return SceneID; }

    // 最初の決定入力を受け取り、開始確認メニューを開く。
    void ProcessInput(const struct toy::InputState& input) override;

    // タイトル / ストーリー中はポーズメニューを開かない
    bool AllowsPause() const override { return false; }
protected:
    // タイトル画面の固定カメラと開始確認の選択肢を用意する。
    void DefineWorld() override;
private:
    toy::ChoiceListActor* mMenu = nullptr;
};

} // namespace onitaiji
