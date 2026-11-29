// SnowPastel FX experiment. SPDX-License-Identifier: LGPL-2.1-only
#include "llviewerprecompiledheaders.h"
#include "llsnowpastelfx.h"
#include "snowpastelfxstate.h"
#include "compiler.h"
#include "llviewercontrol.h"
#include "llrendertarget.h"
#include "llvertexbuffer.h"
#include "lldir.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <vector>

namespace
{
// Main-thread metadata for the UI. No GL queries or compiler work in draw().
struct FXControlsState
{
    std::string file;
    U32 revision = 0;
    snowpastel_fx::Options options;
    bool ready = false;
    bool has_strength = false;
    F32 default_strength = 0.f;
} sControls;
// Viewer reserves 0..NUM_UNIFORM_BLOCKS-1. This experiment owns the next slot.
constexpr GLuint FX_UBO_BINDING = LLGLSLShader::NUM_UNIFORM_BLOCKS;
GLuint compileStage(GLenum type, const std::string& source, std::string& error)
{
    const GLuint shader = glCreateShader(type);
    const char* text = source.c_str();
    glShaderSource(shader, 1, &text, nullptr);
    glCompileShader(shader);
    GLint complete = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &complete);
    if (!complete)
    {
        char log[4096] = {};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        error = log;
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}
void status(const std::string& text)
{
    gSavedSettings.setString("SnowPastelFXStatus", text.substr(0, 512));
}
}

LLSnowPastelFX& LLSnowPastelFX::instance()
{
    static LLSnowPastelFX instance;
    return instance;
}

bool snowpastelFXReady(const std::string& file)
{
    const std::string include_path = gSavedSettings.getString("SnowPastelFXIncludePath");
    return sControls.ready && file == sControls.file &&
        sControls.revision == gSavedSettings.getU32("SnowPastelFXReload") &&
        sControls.options.reshade_mode == gSavedSettings.getBOOL("SnowPastelFXReShadeMode") &&
        sControls.options.include_path == std::filesystem::path(std::u8string(include_path.begin(), include_path.end()));
}

bool snowpastelFXStrengthDefault(const std::string& file, F32& value)
{
    if (!snowpastelFXReady(file) || !sControls.has_strength) return false;
    value = sControls.default_strength;
    return true;
}

void LLSnowPastelFX::release()
{
    sControls.ready = false;
    mShader.unload();
    if (mUniformBuffer) glDeleteBuffers(1, &mUniformBuffer);
    if (mSampler) glDeleteSamplers(1, &mSampler);
    if (mReadFramebuffer) glDeleteFramebuffers(1, &mReadFramebuffer);
    mUniformBuffer = mSampler = 0;
    mReadFramebuffer = 0;
    mUniformData.clear();
}

void LLSnowPastelFX::reset()
{
    release();
    mAttempted = false;
}

bool LLSnowPastelFX::fail(const std::string& error)
{
    release();
    status("FX unavailable; world unchanged: " + error);
    LL_WARNS("ShadeFX") << "FX unavailable; using incoming world image: " << error.substr(0, 1024) << LL_ENDL;
    return false;
}

bool LLSnowPastelFX::ensure(const std::string& file, U32 revision, const snowpastel_fx::Options& options)
{
    if (mAttempted && file == mFile && revision == mRevision &&
        options.width == mOptions.width && options.height == mOptions.height &&
        options.color_bit_depth == mOptions.color_bit_depth &&
        options.reshade_mode == mOptions.reshade_mode && options.include_path == mOptions.include_path)
        return mShader.isComplete();
    reset();
    mAttempted = true;
    mFile = file;
    mRevision = revision;
    mOptions = options;
    if (gGLManager.mGLVersion < 4.3f)
        return fail("This FX prototype requires OpenGL 4.3");
    snowpastel_fx::Effect effect;
    std::string error;
    const std::filesystem::path source_path(std::u8string(file.begin(), file.end()));
    if (!snowpastel_fx::compile(source_path, effect, error, options))
        return fail(error);

    const GLuint vertex = compileStage(GL_VERTEX_SHADER, effect.vertex_glsl, error);
    if (!vertex) return fail(error);
    const GLuint fragment = compileStage(GL_FRAGMENT_SHADER, effect.fragment_glsl, error);
    if (!fragment) { glDeleteShader(vertex); return fail(error); }
    mShader.mName = "SnowPastel ReShade FX single pass";
    mShader.mProgramObject = glCreateProgram();
    if (!mShader.mProgramObject)
    {
        glDeleteShader(vertex); glDeleteShader(fragment);
        return fail("OpenGL program allocation failed");
    }
    mShader.attachObject(vertex);
    mShader.attachObject(fragment);
    for (auto& hash : mShader.mMatHash) hash = 0xFFFFFFFF;
    mShader.mLightHash = 0xFFFFFFFF;
    mShader.clearStats();
    LLGLSLShader::sInstances.insert(&mShader);
    if (!mShader.mapAttributes() || !mShader.mapUniforms())
    {
        LLGLSLShader::unbind();
        return fail("Generated GLSL failed to link");
    }
    LLGLSLShader::unbind();
    const GLuint block = glGetUniformBlockIndex(mShader.mProgramObject, "_Globals");
    if (block == GL_INVALID_INDEX) return fail("Strength uniform block was not active");
    GLint block_size = 0;
    glGetActiveUniformBlockiv(mShader.mProgramObject, block, GL_UNIFORM_BLOCK_DATA_SIZE, &block_size);
    if (block_size <= 0 || block_size > 65536 || effect.uniform_defaults.size() > (U32)block_size)
        return fail("Invalid linked uniform layout");
    glUniformBlockBinding(mShader.mProgramObject, block, FX_UBO_BINDING);
    mStrengthOffset = effect.strength_offset;
    GLint old_buffer = 0;
    glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &old_buffer);
    glGenBuffers(1, &mUniformBuffer);
    if (!mUniformBuffer) return fail("OpenGL uniform buffer allocation failed");
    glBindBuffer(GL_UNIFORM_BUFFER, mUniformBuffer);
    std::vector<unsigned char> initial(block_size, 0);
    std::copy(effect.uniform_defaults.begin(), effect.uniform_defaults.end(), initial.begin());
    mUniformData = initial;
    mDefaultStrength = effect.default_strength;
    glBufferData(GL_UNIFORM_BUFFER, block_size, initial.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_UNIFORM_BUFFER, old_buffer);
    glGenSamplers(1, &mSampler);
    if (!mSampler) return fail("OpenGL sampler allocation failed");
    glSamplerParameteri(mSampler, GL_TEXTURE_MIN_FILTER, effect.linear_sampler ? GL_LINEAR : GL_NEAREST);
    glSamplerParameteri(mSampler, GL_TEXTURE_MAG_FILTER, effect.linear_sampler ? GL_LINEAR : GL_NEAREST);
    glSamplerParameteri(mSampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(mSampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(mSampler, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glSamplerParameterf(mSampler, GL_TEXTURE_MIN_LOD, 0.f);
    glSamplerParameterf(mSampler, GL_TEXTURE_MAX_LOD, 0.f);
    glGenFramebuffers(1, &mReadFramebuffer);
    if (!mReadFramebuffer) return fail("OpenGL alpha-copy framebuffer allocation failed");
    sControls.file = file;
    sControls.revision = revision;
    sControls.options = options;
    sControls.has_strength = mStrengthOffset != UINT32_MAX;
    sControls.default_strength = mDefaultStrength;
    sControls.ready = true;
    status("Loaded FX: " + effect.technique + " (one COLOR pass)");
    LL_INFOS("ShadeFX") << "Loaded FX: " << effect.technique << "; file=" << file
                       << "; uniform bytes=" << block_size << "; mode=" << options.reshade_mode
                       << "; dimensions=" << options.width << "x" << options.height << LL_ENDL;
    for (const auto& uniform : effect.uniforms)
        LL_INFOS("ShadeFX") << "Uniform " << uniform.name << "; offset=" << uniform.offset
                           << "; components=" << uniform.defaults.size() << LL_ENDL;
    return true;
}

bool LLSnowPastelFX::apply(LLRenderTarget*& source, LLRenderTarget*& target, LLVertexBuffer* triangle)
{
    if (!gSavedSettings.getBOOL("SnowPastelFXEnabled")) return false;
    std::string file = gSavedSettings.getString("SnowPastelFXFile");
    if (file.empty())
        file = gDirUtilp->getExpandedFilename(LL_PATH_APP_SETTINGS, "shade_fx", "SnowPastelMonochrome.fx");
    snowpastel_fx::Options options;
    options.width = source->getWidth();
    options.height = source->getHeight();
    options.color_bit_depth = gSavedSettings.getBOOL("RenderHighPrecisionPostProcess") ? 16 : 8;
    options.reshade_mode = gSavedSettings.getBOOL("SnowPastelFXReShadeMode");
    const std::string include_path = gSavedSettings.getString("SnowPastelFXIncludePath");
    options.include_path = std::filesystem::path(std::u8string(include_path.begin(), include_path.end()));
    try
    {
        if (!ensure(file, gSavedSettings.getU32("SnowPastelFXReload"), options)) return false;
    }
    catch (const std::exception& error)
    {
        return fail(error.what());
    }
    F32 strength = gSavedSettings.getF32("SnowPastelFXStrength");
    const bool override_strength = !options.reshade_mode || gSavedSettings.getBOOL("SnowPastelFXOverrideStrength");
    if (override_strength && !std::isfinite(strength)) return false;
    strength = llclamp(strength, 0.f, 1.f);

    // Restore the generic UBO binding, indexed binding/range, and sampler.
    GLint old_buffer = 0, old_indexed = 0, old_sampler = 0;
    GLint64 old_offset = 0, old_size = 0;
    glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &old_buffer);
    glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, FX_UBO_BINDING, &old_indexed);
    if (old_indexed)
    {
        glGetInteger64i_v(GL_UNIFORM_BUFFER_START, FX_UBO_BINDING, &old_offset);
        glGetInteger64i_v(GL_UNIFORM_BUFFER_SIZE, FX_UBO_BINDING, &old_size);
    }
    glGetIntegeri_v(GL_SAMPLER_BINDING, 0, &old_sampler);
    glBindBuffer(GL_UNIFORM_BUFFER, mUniformBuffer);
    const F32 effective_strength = override_strength ? strength : mDefaultStrength;
    if (mStrengthOffset != UINT32_MAX)
        std::memcpy(mUniformData.data() + mStrengthOffset, &effective_strength, sizeof(effective_strength));
    glBufferSubData(GL_UNIFORM_BUFFER, 0, static_cast<GLsizeiptr>(mUniformData.size()), mUniformData.data());
    glBindBufferBase(GL_UNIFORM_BUFFER, FX_UBO_BINDING, mUniformBuffer);
    glBindBuffer(GL_UNIFORM_BUFFER, old_buffer);
    target->bindTarget();
    // Preserve incoming alpha in Viewer code, even when an unmodified FX
    // returns float3. No source/preprocessed/GLSL wrapper is injected.
    gGL.flush();
    GLint old_read_framebuffer = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &old_read_framebuffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, mReadFramebuffer);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, source->getTexture(), 0);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glBlitFramebuffer(0, 0, source->getWidth(), source->getHeight(),
                      0, 0, target->getWidth(), target->getHeight(), GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, old_read_framebuffer);
    // renderFinalize establishes RGB+alpha writes before the effect chain.
    // Use Viewer's state tracker as well as OpenGL when disabling alpha writes.
    gGL.setColorMask(true, false);
    mShader.bind();
    source->bindTexture(0, 0, LLTexUnit::TFO_POINT);
    glBindSampler(0, mSampler);
    triangle->setBuffer();
    triangle->drawArrays(LLRender::TRIANGLES, 0, 3);
    gGL.setColorMask(true, true);
    glBindSampler(0, old_sampler);
    mShader.unbind();
    target->flush();
    if (old_indexed && old_size > 0)
        glBindBufferRange(GL_UNIFORM_BUFFER, FX_UBO_BINDING, old_indexed, old_offset, old_size);
    else
        glBindBufferBase(GL_UNIFORM_BUFFER, FX_UBO_BINDING, old_indexed);
    glBindBuffer(GL_UNIFORM_BUFFER, old_buffer);
    std::swap(source, target);
    return true;
}
