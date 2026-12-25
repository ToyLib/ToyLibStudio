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
    // デバッグ用の基準線を更新する。
    void Update(float deltaTime) override;

protected:
    // 草原で使う描画用キャプチャを登録する。
    void DefineWorld() override;
    // レイアウトで確定したプレイ範囲に境界を作る。
    void OnLayoutLoaded() override;
};

} // namespace onitaiji
