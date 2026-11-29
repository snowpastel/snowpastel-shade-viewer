// SnowPastel FX experiment. SPDX-License-Identifier: LGPL-2.1-only
#pragma once
#include "llglslshader.h"
#include "compiler.h"
#include <string>
#include <cstdint>
class LLRenderTarget;
class LLVertexBuffer;

class LLSnowPastelFX
{
public:
    static LLSnowPastelFX& instance();
    bool apply(LLRenderTarget*& source, LLRenderTarget*& target, LLVertexBuffer* triangle);
    void reset(); // Called while a GL context is current, before shader unload.
private:
    bool ensure(const std::string& file, U32 revision, const snowpastel_fx::Options& options);
    bool fail(const std::string& error);
    void release();
    LLGLSLShader mShader;
    GLuint mUniformBuffer = 0;
    GLuint mSampler = 0;
    GLuint mReadFramebuffer = 0;
    uint32_t mStrengthOffset = UINT32_MAX;
    snowpastel_fx::Options mOptions;
    std::vector<unsigned char> mUniformData;
    float mDefaultStrength = 0.f;
    std::string mFile;
    U32 mRevision = 0;
    bool mAttempted = false;
};
