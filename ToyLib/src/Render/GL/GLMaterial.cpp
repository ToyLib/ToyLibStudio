#include "GLMaterial.h"
#include "Render/GL/GLShader.h"
#include "Render/GL/UniformNamesGL.h"
#include "Asset/Material/Texture.h"

namespace toy {

// シェーダーを直接受け取る場合と共有ポインタで受け取る場合で、同じ材質設定を使う。
void BindGLMaterial(GLShader& shader, const ResolvedMeshMaterial& material,
                    int unit, Texture* fallback)
{
    namespace uniform = glsl::Material;
    shader.SetBooleanUniform(uniform::OverrideEnable, material.overrideEnabled);
    shader.SetVectorUniform(uniform::OverrideColor, material.overrideColor);
    shader.SetVectorUniform(uniform::BaseColor, material.baseColor);
    shader.SetFloatUniform(uniform::SpecPower, material.specPower);
    if (auto* map = material.map ? material.map : fallback)
    {
        map->SetActive(unit);
    }
    shader.SetTextureUniform(uniform::BaseMap, unit);
    shader.SetBooleanUniform(uniform::UseTexture, material.useTexture);
    shader.SetBooleanUniform("uRepeatUV", material.repeatUV);
}

void Material::BindToShader(GLShader* shader, int textureUnit) const
{
    if (shader)
    {
        BindGLMaterial(*shader, ResolveMeshMaterial(this), textureUnit, nullptr);
    }
}

void Material::BindToShader(std::shared_ptr<GLShader> shader, int textureUnit) const
{
    BindToShader(shader.get(), textureUnit);
}

} // namespace toy
