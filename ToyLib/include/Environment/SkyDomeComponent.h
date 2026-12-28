#pragma once

#include "Graphics/VisualComponent.h"
#include <memory>

namespace toy {

class VertexArray;

// 空を描くドームの形状と描画項目を管理する。天候や宇宙背景の描画でも共用する。
class SkyDomeComponent : public VisualComponent
{
public:
    SkyDomeComponent(class Actor* owner, int drawOrder = 0, VisualLayer layer = VisualLayer::Sky);
    ~SkyDomeComponent() override;          // VertexArray の型が確定する実装側で定義する。

    void OnUpdate(float deltaTime) override;
    void GatherRenderItems(class RenderQueue& outQueue) override;

protected:
    virtual void FillSkyPayload(struct SkyDomePayload&) const {}
    std::unique_ptr<VertexArray>      mSkyVAO;

    float mSkyScale{200.0f};
};

} // namespace toy
