#pragma once

#include "Utils/MathUtil.h"
#include <memory>
#include "Engine/Core/Actor.h"

namespace toy {

//==============================================================================
// SceneCaptureRequest
//  - Draw() の前に登録する別視点の描画要求。処理が終わるまで描画先を共有ポインタで保持する。
//==============================================================================
struct SceneCaptureRequest
{
    std::shared_ptr<class IRenderTarget> rt;

    Matrix4 view{Matrix4::Identity};
    Matrix4 proj{Matrix4::Identity};

    ActorHandle hiddenActor;
    bool drawUI{};

    // キャプチャ対象の選択。drawUI と drawOverlay は予約項目。
    bool drawSky{true};
    bool drawWorld{true};
    bool drawOverlay{};
};

} // namespace toy
