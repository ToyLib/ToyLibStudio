#pragma once
#include "Utils/MathUtil.h"
#include "Render/RenderHandles.h"
#include <memory>

namespace toy {

//======================================================
// Material
//  - シェーダへ送るマテリアル情報を保持
//  - Texture, 色, Shininess などを統合
//  - Renderer 側で Shader と組み合わせて使用される
//======================================================
class Material
{
public:
    Material();

#if TOY_ENABLE_OPENGL
    // OpenGL のシェーダーに材質を設定する。textureUnit はベースマップの割り当て先。
    //   textureUnit … DiffuseMap を貼るスロット番号（通常 0）
    void BindToShader(std::shared_ptr<class GLShader> shader,
                      int textureUnit = 0) const;

    void BindToShader(class GLShader* shader,
                      int textureUnit = 0) const;

#endif
    //--- テクスチャ関連 ------------------------------------
    void SetDiffuseMap(std::shared_ptr<class Texture> tex)
    {
        mDiffuseMap = std::move(tex);
    }

    //--- 光沢（スペキュラー強度） ---------------------------
    void SetSpecPower(float power) { mShininess = power; }

    //--- カラー設定 -----------------------------------------
    void SetDiffuseColor(const Vector3& color)  { mDiffuseColor  = color; }
    void SetSpecularColor(const Vector3& color) { mSpecularColor = color; }
    void SetAmbientColor(const Vector3& color)  { mAmbientColor  = color; }

    // DiffuseMap を無視して単色で描画したいときに使用
    void SetOverrideColor(bool enable, const Vector3& color);

    // 「テクスチャを使う意思」(DiffuseMap が無い場合は自動的に false になる)
    void SetRepeatUV(bool repeat) { mRepeatUV = repeat; }
    bool RepeatUV() const { return mRepeatUV; }
    void SetUseTexture(bool use) { mUseTexture = use; }
    
    TextureHandle GetDiffuseTextureHandle() const;
    
    //--- getters（VK/RenderItemから参照する用） ----------------
    const Vector3& GetDiffuseColor() const  { return mDiffuseColor; }
    const Vector3& GetUniformColor() const  { return mUniformColor; }
    bool GetOverrideColor() const           { return mOverrideColor; }

    float GetSpecPower() const              { return mShininess; }

    // “意思” + 実体 の両方を見て最終判定するのが安全
    bool WantsUseTexture() const            { return mUseTexture; }
    bool HasDiffuseMap() const              { return (mDiffuseMap != nullptr); }
    bool UseTextureFinal() const            { return mUseTexture && (mDiffuseMap != nullptr); }

    std::shared_ptr<class Texture> GetDiffuseMap() const { return mDiffuseMap; }

private:
    //--- 基本テクスチャ -------------------------------------
    std::shared_ptr<class Texture> mDiffuseMap;

    //--- 光沢値（Phong/Blinn 用） ----------------------------
    float mShininess { 32.0f };

    //--- マテリアルカラーセット -----------------------------
    Vector3 mAmbientColor  { 0.5f, 0.5f, 0.5f };
    Vector3 mDiffuseColor  { 0.8f, 0.8f, 0.8f };
    Vector3 mSpecularColor { 1.0f, 1.0f, 1.0f };

    //--- 完全に単色化する場合の制御 -------------------------
    bool    mOverrideColor { false };
    Vector3 mUniformColor  { Vector3::Zero };

    // 「テクスチャを使う意思」フラグ
    bool mUseTexture { true };
    bool mRepeatUV { false };
};

} // namespace toy
