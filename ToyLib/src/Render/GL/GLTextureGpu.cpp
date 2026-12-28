#include "Asset/Material/Texture.h"
#include "Utils/Log.h"
#include "Render/GL/GLTextureGPU.h"

#include "glad/glad.h"

#include <algorithm>

namespace toy {

unsigned int GLTextureGPU::NativeID(const Texture& texture)
{
    const auto* gl = dynamic_cast<const GLTextureGPU*>(texture.GetGPU());
    return gl ? gl->mTextureID : 0;
}

namespace {

// Uploads use the current texture unit. Preserve its binding so SetActive's
// cache continues to describe the actual OpenGL state.
class ScopedTextureBinding
{
public:
    explicit ScopedTextureBinding(GLuint texture)
    {
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &mPrevious);
        glBindTexture(GL_TEXTURE_2D, texture);
    }

    ~ScopedTextureBinding()
    {
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(mPrevious));
    }

    ScopedTextureBinding(const ScopedTextureBinding&) = delete;
    ScopedTextureBinding& operator=(const ScopedTextureBinding&) = delete;

private:
    GLint mPrevious{};
};

} // namespace

unsigned int GLTextureGPU::sCurrentTextureIDPerUnit[32] = {};

GLTextureGPU::GLTextureGPU()
{
}

GLTextureGPU::~GLTextureGPU()
{
    Unload();
}

void GLTextureGPU::DrainGLErrors()
{
    while (glGetError() != GL_NO_ERROR)
    {
    }
}

bool GLTextureGPU::LogGLError(const char* tag)
{
    GLenum err = glGetError();
    if (err == GL_NO_ERROR)
    {
        return false;
    }
    toy::LogError("[GL ERROR] %s : 0x%x", tag, err);
    return true;
}

bool GLTextureGPU::CreateFromPixels(const void* pixels,
                                    int width,
                                    int height,
                                    bool hasAlpha)
{
    if (!pixels || width <= 0 || height <= 0)
    {
        toy::LogError("[GLTextureGPU] CreateFromPixels invalid args");
        return false;
    }

    DrainGLErrors();

    Unload();

    mWidth  = width;
    mHeight = height;

    glGenTextures(1, &mTextureID);
    if (LogGLError("glGenTextures"))
    {
        return false;
    }
    if (mTextureID == 0)
    {
        toy::LogError("[GLTextureGPU] glGenTextures returned 0");
        return false;
    }

    const ScopedTextureBinding binding(mTextureID);
    if (LogGLError("glBindTexture"))
    {
        return false;
    }

    GLint prevUnpack = 0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevUnpack);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    const GLenum srcFormat = hasAlpha ? GL_RGBA : GL_RGB;
    const GLenum internal  = hasAlpha ? GL_RGBA8 : GL_RGB8;

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glTexImage2D(GL_TEXTURE_2D, 0, internal,
                 width, height, 0,
                 srcFormat, GL_UNSIGNED_BYTE, pixels);

    const bool uploaded = !LogGLError("glTexImage2D");
    glPixelStorei(GL_UNPACK_ALIGNMENT, prevUnpack);
    return uploaded;
}

void GLTextureGPU::CreateShadowMap(int width, int height)
{
    if (width <= 0 || height <= 0)
    {
        toy::LogError("[GLTextureGPU] CreateShadowMap invalid args");
        return;
    }

    Unload();

    mWidth  = width;
    mHeight = height;

    glGenTextures(1, &mTextureID);
    const ScopedTextureBinding binding(mTextureID);

    glTexImage2D(
        GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F,
        width, height, 0,
        GL_DEPTH_COMPONENT, GL_FLOAT,
        nullptr
    );

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
}

void GLTextureGPU::CreateRenderColorRGBA8(int w, int h)
{
    if (w <= 0 || h <= 0)
    {
        toy::LogError("[GLTextureGPU] CreateRenderColorRGBA8 invalid args");
        return;
    }

    Unload();

    mWidth  = w;
    mHeight = h;

    glGenTextures(1, &mTextureID);
    const ScopedTextureBinding binding(mTextureID);

    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_RGBA8,
        w,
        h,
        0,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        nullptr
    );

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}


void GLTextureGPU::SetActive(int unit)
{
    if (unit < 0 || unit >= 32)
    {
        return;
    }

    // ID が 0 の場合もバインドを解除し、直前のテクスチャを残さない。
    if (sCurrentTextureIDPerUnit[unit] == mTextureID)
    {
        return;
    }

    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, mTextureID); // mTextureID==0 なら unbind

    sCurrentTextureIDPerUnit[unit] = mTextureID;
}

void GLTextureGPU::Unload()
{
    if (mTextureID != 0)
    {
        glDeleteTextures(1, &mTextureID);

        // 削除した ID を参照するキャッシュをすべて無効にする。
        for (int i = 0; i < 32; ++i)
        {
            if (sCurrentTextureIDPerUnit[i] == mTextureID)
            {
                sCurrentTextureIDPerUnit[i] = 0;
            }
        }

        mTextureID = 0;
    }

    mWidth  = 0;
    mHeight = 0;
}
} // namespace toy
