#pragma once

#include "Render/RenderItem.h"

namespace toy {

class VKPipeline;
class VKPipelineLibrary;

// パイプラインの所有権はライブラリにある。name はエラー時の識別にも使う。
struct VKResolvedPipeline
{
    const char* name {};
    VKPipeline* pipe {};
};

namespace VKPipelineResolver {

// 影生成などで item.pass と異なるパスを実行する場合は、実行先のパスを明示する。
const char* SelectName(const RenderItem& item, RenderPass pass);
VKResolvedPipeline Resolve(const VKPipelineLibrary& library, const RenderItem& item, RenderPass pass);

} // namespace VKPipelineResolver
} // namespace toy
