#pragma once

#include "FieldSceneBase.h"

namespace onitaiji {

// 雪原専用のカメラを登録する。プレイヤー生成と HUD は草原と共通。
class SnowScene : public FieldSceneBase
{
public:
    static constexpr auto SceneID = "Snow";
    // GameFlow とレイアウトが雪原を識別する ID を返す。
    const char* GetSceneID() const override { return SceneID; }
    // デバッグ用の基準線を更新する。
    void Update(float deltaTime) override;

protected:
    // 雪原で使う描画用キャプチャを登録する。
    void DefineWorld() override;
    // レイアウトで確定したプレイ範囲に境界を作る。
    void OnLayoutLoaded() override;
};

} // namespace onitaiji
