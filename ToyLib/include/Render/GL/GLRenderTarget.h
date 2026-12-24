//======================================================================
// GLRenderTarget.h
//======================================================================
#pragma once

#include "Render/IRenderTarget.h"

#include <cstdint>

namespace toy {

//==============================================================
// GLRenderTarget
//==============================================================
class GLRenderTarget : public IRenderTarget
{
public:
    ~GLRenderTarget() override;

    bool Create(int w, int h) override;
    void Unload() override;

    void Bind() override;
    void Unbind() override;

    // 描画領域のサイズ変更に合わせて描画先を更新する。
    bool Resize(int w, int h) override;

private:
    uint32_t mFBO      { 0 };
    uint32_t mDepthRBO { 0 };
};
} // namespace toy
