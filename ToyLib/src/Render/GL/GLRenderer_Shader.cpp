//==============================================================================
// GLRenderer_Shader.cpp
//  - LoadShaders
//  - GetShader
//==============================================================================

#include "Render/GL/GLRenderer.h"
#include "../MeshShader.h"

#include "Render/GL/GLShader.h"
#include "glad/glad.h"

#include <memory>
#include <string>

namespace toy {

// 描画パスから参照する GL プログラムを読み込み、描画時に使うキーに対応付ける。
bool GLRenderer::LoadShaders()
{
    std::string vShaderName;
    std::string fShaderName;
    
    // 共通のシェーダーディレクトリを起点に、OpenGL 用のソースを読み込む。
    mShaderPath = mShaderPath + "GL/";

    // Weather overlay
    vShaderName = mShaderPath + "WeatherScreen.vert";
    fShaderName = mShaderPath + "WeatherScreen.frag";
    mShaders["WeatherOverlay"] = std::make_shared<GLShader>();
    if (!mShaders["WeatherOverlay"]->Load(vShaderName.c_str(), fShaderName.c_str()))
    {
        return false;
    }

    // PostEffect
    vShaderName = mShaderPath + "PostEffect.vert";
    fShaderName = mShaderPath + "PostEffect.frag";
    mShaders["PostEffect"] = std::make_shared<GLShader>();
    if (!mShaders["PostEffect"]->Load(vShaderName.c_str(), fShaderName.c_str()))
    {
        return false;
    }

    // Fade
    vShaderName = mShaderPath + "PostEffect.vert";
    fShaderName = mShaderPath + "Fade.frag";
    mShaders["Fade"] = std::make_shared<GLShader>();
    if (!mShaders["Fade"]->Load(vShaderName.c_str(), fShaderName.c_str()))
    {
        return false;
    }

    // Mesh (Phong)
    vShaderName = mShaderPath + "StaticMesh.vert";
    fShaderName = mShaderPath + "MeshPhong.frag";
    mShaders[MeshProgramName(MeshShader::Mesh)] = std::make_shared<GLShader>();
    if (!mShaders[MeshProgramName(MeshShader::Mesh)]->Load(vShaderName.c_str(), fShaderName.c_str()))
    {
        return false;
    }
    
    
    // Ocean uses the same world-space vertex outputs as Mesh.
    fShaderName = mShaderPath + "Ocean.frag";
    mShaders["Ocean"] = std::make_shared<GLShader>();
    if (!mShaders["Ocean"]->Load(vShaderName.c_str(), fShaderName.c_str()))
    {
        return false;
    }

    // Skinned
    vShaderName = mShaderPath + "SkinnedMesh.vert";
    fShaderName = mShaderPath + "MeshPhong.frag";
    mShaders[MeshProgramName(MeshShader::Skinned)] = std::make_shared<GLShader>();
    if (!mShaders[MeshProgramName(MeshShader::Skinned)]->Load(vShaderName.c_str(), fShaderName.c_str()))
    {
        return false;
    }
    

    // UnlitQuad
    vShaderName = mShaderPath + "UnlitQuad.vert";
    fShaderName = mShaderPath + "UnlitQuad.frag";
    mShaders["UnlitQuad"] = std::make_shared<GLShader>();
    if (!mShaders["UnlitQuad"]->Load(vShaderName.c_str(), fShaderName.c_str()))
    {
        return false;
    }

    // Sprite
    vShaderName = mShaderPath + "Sprite.vert";
    fShaderName = mShaderPath + "Sprite.frag";
    mShaders["Sprite"] = std::make_shared<GLShader>();
    if (!mShaders["Sprite"]->Load(vShaderName.c_str(), fShaderName.c_str()))
    {
        return false;
    }

    // Sprite initial 2D ViewProj
    mShaders["Sprite"]->SetActive();
    {
        Matrix4 viewProj = Matrix4::CreateSimpleViewProj(mScreenWidth, mScreenHeight);
        mShaders["Sprite"]->SetMatrixUniform("uViewProj", viewProj);
    }

    // GPU particle update (Transform Feedback)
    vShaderName = mShaderPath + "ParticleUpdate.vert";
    {
        auto update = std::make_shared<GLShader>();
        update->LoadWithTransformFeedback(
            vShaderName,
            "", // fragなし
            { "tfPos", "tfVel", "tfLife" },
            GL_INTERLEAVED_ATTRIBS
        );
        mShaders["ParticleUpdate"] = update;
    }

    auto points = std::make_shared<GLShader>();
    if (!points->Load((mShaderPath + "PointCloud.vert").c_str(),
                      (mShaderPath + "PointCloud.frag").c_str()))
    {
        return false;
    }
    mShaders["PointCloud"] = points;

    // Particle render
    vShaderName = mShaderPath + "Particle.vert";
    fShaderName = mShaderPath + "Particle.frag";
    {
        auto render = std::make_shared<GLShader>();
        render->Load(vShaderName, fShaderName);
        mShaders["Particle"] = render;
    }

    // UnlitWire
    vShaderName = mShaderPath + "UnlitWire.vert";
    fShaderName = mShaderPath + "UnlitWire.frag";
    mShaders["UnlitWire"] = std::make_shared<GLShader>();
    if (!mShaders["UnlitWire"]->Load(vShaderName.c_str(), fShaderName.c_str()))
    {
        return false;
    }

    // Shadow (Skinned)
    vShaderName = mShaderPath + "ShadowMapping_Skinned.vert";
    fShaderName = mShaderPath + "ShadowMapping.frag";
    mShaders[MeshProgramName(MeshShader::ShadowSkinned)] = std::make_shared<GLShader>();
    if (!mShaders[MeshProgramName(MeshShader::ShadowSkinned)]->Load(vShaderName.c_str(), fShaderName.c_str()))
    {
        return false;
    }

    // Shadow (Mesh)
    vShaderName = mShaderPath + "ShadowMapping_Mesh.vert";
    fShaderName = mShaderPath + "ShadowMapping.frag";
    mShaders[MeshProgramName(MeshShader::ShadowMesh)] = std::make_shared<GLShader>();
    if (!mShaders[MeshProgramName(MeshShader::ShadowMesh)]->Load(vShaderName.c_str(), fShaderName.c_str()))
    {
        return false;
    }

    // RenderSurface
    vShaderName = mShaderPath + "RenderSurface.vert";
    fShaderName = mShaderPath + "RenderSurface.frag";
    mShaders["RenderSurface"] = std::make_shared<GLShader>();
    if (!mShaders["RenderSurface"]->Load(vShaderName.c_str(), fShaderName.c_str()))
    {
        return false;
    }

    // SkyDome
    vShaderName = mShaderPath + "WeatherDome.vert";
    fShaderName = mShaderPath + "WeatherDome.frag";
    mShaders["SkyDome"] = std::make_shared<GLShader>();
    if (!mShaders["SkyDome"]->Load(vShaderName.c_str(), fShaderName.c_str()))
    {
        return false;
    }

    // Default view/proj
    mViewMatrix = Matrix4::CreateLookAt(
        Vector3(0, 0.5f, -3),
        Vector3(0, 0, 10),
        Vector3::UnitY
    );
    mProjectionMatrix = Matrix4::CreatePerspectiveFOV(
        Math::ToRadians(mPerspectiveFOV),
        mScreenWidth,
        mScreenHeight,
        1.0f,
        2000.0f
    );

    return true;
}

std::shared_ptr<GLShader> GLRenderer::GetShader(const std::string& name)
{
    auto itr = mShaders.find(name);
    return (itr != mShaders.end()) ? itr->second : nullptr;
}

} // namespace toy
