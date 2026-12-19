#pragma once

//======================================================================
//  GLBindingPoints.h
//  ・ボーン、通常描画、影生成の UBO が同じバインディングを使わないよう番号をまとめて管理する。
//  ・GLShader::Load() や GLRenderer で使用
//======================================================================

#include "glad/glad.h"

namespace toy::gl
{
    constexpr GLuint kBonePaletteBinding = 0;   // ボーン行列
    constexpr GLuint kSceneUBOBinding    = 1;   // 通常描画のシーン情報
    constexpr GLuint kShadowUBOBinding   = 2;   // 影の深度パス用のシーン情報
}
