#include "GLMaterial.h"
#include "Render/GL/GLShader.h"
#include "Render/GL/UniformNamesGL.h"
#include "Asset/Material/Texture.h"

namespace toy {

void BindGLMaterial(GLShader& shader, const ResolvedMeshMaterial& material,
                    int unit, Texture* fallback)
{
    namespace uniform = glsl::Material;
    shader.SetBooleanUniform(uniform::OverrideEnable, material.overrideEnabled);
    shader.SetVectorUniform(uniform::OverrideColor, material.overrideColor);
    shader.SetVectorUniform(uniform::BaseColor, material.baseColor);
    shader.SetFloatUniform(uniform::SpecPower, material.specPower);
    shader.SetFloatUniform("uSpecularStrength", material.specularStrength);
    if (auto* map = material.map ? material.map : fallback)
    {
        map->SetActive(unit);
    }
    shader.SetTextureUniform(uniform::BaseMap, unit);
    shader.SetBooleanUniform(uniform::UseTexture, material.useTexture);
    shader.SetBooleanUniform("uRepeatUV", material.repeatUV);
}

} // namespace toy
