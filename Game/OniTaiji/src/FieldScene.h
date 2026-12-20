#pragma once

#include "FieldSceneBase.h"

namespace onitaiji {

// 草原の会話・鏡面と水面用のキャプチャ・雪原への移動メニューを設定する。
class FieldScene : public FieldSceneBase
{
public:
    static constexpr auto SceneID = "Field";
    // GameFlow とレイアウトが草原を識別する ID を返す。
    const char* GetSceneID() const override { return SceneID; }
    // シーン内の時計表示とデバッグ用の基準線を更新する。
    void Update(float deltaTime) override;
    // 雪原への移動をポーズメニューから選べるようにする。
    std::vector<toy::kit::PauseMenuItem> GetPauseMenuItems() override;

protected:
    // 草原で使う描画用キャプチャと師匠の会話を登録する。
    void DefineWorld() override;
    // レイアウトで確定したプレイ範囲に境界を作る。
    void OnLayoutLoaded() override;
};

} // namespace onitaiji
