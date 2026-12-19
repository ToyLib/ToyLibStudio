#pragma once
#include "Render/ResolvedMeshMaterial.h"

namespace toy
{
class GLShader;
// 解決済みの材質を GL の uniform に反映する。マップがない場合は指定された代替画像をバインドする。
void BindGLMaterial(GLShader& shader, const ResolvedMeshMaterial& material,
                    int unit, Texture* fallback);
}
