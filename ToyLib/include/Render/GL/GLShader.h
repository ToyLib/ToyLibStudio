#pragma once

#include "Utils/MathUtil.h"
#include "glad/glad.h"

#include <string>
#include <map>
#include <fstream>
#include <sstream>
#include <iostream>
#include <vector>

namespace toy {

//-------------------------------------------------------------
// GLShader
// ・頂点シェーダ／フラグメントシェーダを読み込み＆リンクして
//   OpenGL のシェーダプログラムとして管理するクラス。
// ・SetActive() で glUseProgram() 相当を行い、各種 uniform を設定。
//-------------------------------------------------------------
class GLShader
{
public:
    GLShader() = default;
    
    //---------------------------------------------------------
    // シェーダ読み込み／破棄
    //---------------------------------------------------------
    
    // シェーダプログラムを読み込み＆コンパイル＆リンク
    //   vertName: 頂点シェーダのファイル名
    //   fragName: フラグメントシェーダのファイル名
    bool Load(const std::string& vertName, const std::string& fragName);
    
    // Transform Feedback 用（fragなしも許可）
    bool LoadWithTransformFeedback(
        const std::string& vertName,
        const std::string& fragName, // 空文字なら frag無し
        const std::vector<const char*>& varyings,
        GLenum bufferMode = GL_INTERLEAVED_ATTRIBS
    );

    GLuint GetProgramID() const { return mShaderProgramID; }
    
    // シェーダプログラムと個別シェーダを破棄
    void Unload();
    
    // このシェーダをアクティブにする（glUseProgram）
    void SetActive();
    
    
    //---------------------------------------------------------
    // uniform 設定（行列・ベクトル・スカラー等）
    //---------------------------------------------------------
    
    // 4x4 行列
    void SetMatrixUniform(const char* name, const Matrix4& matrix);
    
    // 行列配列（スキニング等で使用）
    void SetMatrixUniforms(const char* name, const Matrix4* matrices, unsigned count);
    
    // 3D ベクトル
    void SetVectorUniform(const char* name, const Vector3& vector);
    
    // 2D ベクトル
    void SetVector2Uniform(const char* name, const Vector2& vector);
    
    // 4D ベクトル
    void SetVector4Uniform(const char* name, float x, float y, float z, float w);
    
    // float
    void SetFloatUniform(const char* name, float value);
    
    // bool（内部では int で渡すことが多い）
    void SetBooleanUniform(const char* name, bool value);
    
    // テクスチャユニット番号（sampler2D 等と対応）
    void SetTextureUniform(const char* name, GLuint textureUnit);
    
    // int
    void SetIntUniform(const char* name, int value);

    // uViewProj 専用: Sprite/UnlitQuad はフレーム内で同一値を毎描画送っているため、
    // 前回と同じなら glUniform 呼び出し自体をスキップする
    void SetViewProjUniformIfChanged(const Matrix4& matrix);
    
    
private:
    //---------------------------------------------------------
    // OpenGL オブジェクト ID
    //---------------------------------------------------------
    
    GLuint mVertexShaderID  {};   // 頂点シェーダ
    GLuint mFragShaderID    {};   // フラグメントシェーダ
    GLuint mShaderProgramID {};   // リンク済みプログラム
    
    static GLuint sCurrentShaderID; // 同値スキップ用

    std::map<std::string, GLint, std::less<>> mUniformLocations;
    GLint UniformLocation(const char* name);

    Matrix4 mLastViewProj      {};
    bool    mHasLastViewProj   { false };
    
    
    //---------------------------------------------------------
    // 内部ヘルパー関数
    //---------------------------------------------------------
    
    // シェーダファイルを読み込み、コンパイル
    bool CompileShader(const std::string& fileName, GLenum shaderType, GLuint& outShader);

    // シェーダコンパイル結果チェック
    bool IsCompiled(GLuint shader);

    // シェーダプログラムのリンク＆バリデーションチェック
    bool IsValidProgram();

    // UBO の binding ポイントをプログラムに設定
    // ブロック名が存在しない場合は何もしない（非スキンシェーダでも安全に呼べる）
    void BindUniformBlock(const char* blockName, GLuint bindingPoint);
};

} // namespace toy
