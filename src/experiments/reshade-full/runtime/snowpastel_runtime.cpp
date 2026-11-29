// SnowPastel's explicit OpenGL host adapter. The FX engine and GUI are ReShade's.
// SPDX-License-Identifier: BSD-3-Clause
#include "runtime.hpp"
#include "runtime_internal.hpp"
#include "snowpastel_effect_inputs.hpp"
#include "opengl/opengl_impl_device.hpp"
#include "opengl/opengl_impl_device_context.hpp"
#include "opengl/opengl_impl_swapchain.hpp"
#include "opengl/opengl_impl_type_convert.hpp"
#include "opengl/opengl_impl_state_block.hpp"
#include "dll_log.hpp"
#include "ini_file.hpp"
#include <memory>
#include <algorithm>

// Returns 1 when the entire active effect chain is ready, 0 while loading, and
// a negative value on failure. Never apply a partially prepared chain to a shot.
int reshade::runtime::snowpastel_render_world(api::resource_view rtv, bool capture)
{
    if (!_is_initialized || _frame_count == 0) return 0;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    const auto resource = _device->get_resource_from_view(rtv);
    const auto desc = _device->get_resource_desc(resource);
    size_t permutation = std::numeric_limits<size_t>::max();
    for (;;)
    {
        update_effects();
        if (!is_loading())
        {
            permutation = add_effect_permutation(desc.texture.width, desc.texture.height,
                desc.texture.format, _effect_permutations[0].stencil_format, api::color_space::unknown);
            if (permutation == std::numeric_limits<size_t>::max()) return -2;
            bool ready = true;
            for (size_t index : _technique_sorting)
            {
                const auto &tech = _techniques[index];
                if (!tech.enabled || !_effects_enabled || (capture && !tech.enabled_in_screenshot)) continue;
                if (!snowpastel::missing_input(_effects[tech.effect_index], tech, permutation).empty())
                    return -7;
                if (permutation >= tech.permutations.size() || !tech.permutations[permutation].created)
                {
                    ready = false;
                    const auto request = std::make_pair(tech.effect_index, permutation);
                    if (std::find(_reload_required_effects.begin(), _reload_required_effects.end(), request) == _reload_required_effects.end())
                        _reload_required_effects.push_back(request);
                }
            }
            if (!_last_reload_successful || _preset_is_incomplete) return -3;
            if (ready) break;
        }
        if (!capture) return 0;
        if (std::chrono::steady_clock::now() >= deadline) return -4;
        Sleep(1); // Worker compilation completes independently; update_effects creates GPU objects here.
    }
    const bool saved_screenshot = _should_save_screenshot;
    _should_save_screenshot = capture;
    _effects_rendered_this_frame = false; // One call per world render, not per window present.
    render_effects(_graphics_queue->get_immediate_command_list(), rtv, _snowpastel_srgb_target);
    _should_save_screenshot = saved_screenshot;
    _effects_rendered_this_frame = true;
    return 1;
}

namespace
{
using namespace reshade;
class host_device : public opengl::device_impl
{
public:
    host_device(HDC dc, HGLRC rc, const GladGLContext &gl) : device_impl(dc, rc, gl) {}
    void resize(unsigned w, unsigned h) { _default_fbo_desc.texture.width = w; _default_fbo_desc.texture.height = h; }
};
struct host
{
    HGLRC context = nullptr;
    std::unique_ptr<host_device> device;
    std::unique_ptr<opengl::device_context_impl> queue;
    std::unique_ptr<opengl::swapchain_impl> swapchain;
    std::unique_ptr<runtime> effects;
    std::unique_ptr<opengl::state_block> state;
    api::resource work = {};
    api::resource_view linear = {}, srgb = {};
    GLuint read_fbo = 0, draw_fbo = 0, vao = 0, copy_program = 0;
    unsigned width = 0, height = 0, window_width = 0, window_height = 0;
    unsigned long long renders = 0, captures = 0;
};
// Explicitly destroyed by the host while its GL context is current, not DllMain.
host *s_host = nullptr;
HGLRC current_context()
{
    const auto fn = reinterpret_cast<HGLRC(WINAPI *)()>(GetProcAddress(GetModuleHandleW(L"opengl32.dll"), "wglGetCurrentContext"));
    return fn ? fn() : nullptr;
}
HDC current_dc()
{
    const auto fn = reinterpret_cast<HDC(WINAPI *)()>(GetProcAddress(GetModuleHandleW(L"opengl32.dll"), "wglGetCurrentDC"));
    return fn ? fn() : nullptr;
}
GLADapiproc resolve_gl(const char *name)
{
    const auto system_gl = GetModuleHandleW(L"opengl32.dll");
    const auto get_proc = reinterpret_cast<PROC(WINAPI *)(LPCSTR)>(GetProcAddress(system_gl, "wglGetProcAddress"));
    auto proc = get_proc ? get_proc(name) : nullptr;
    if (proc == nullptr || proc == reinterpret_cast<PROC>(1) || proc == reinterpret_cast<PROC>(2) || proc == reinterpret_cast<PROC>(3) || proc == reinterpret_cast<PROC>(-1))
        proc = GetProcAddress(GetModuleHandleW(L"opengl32.dll"), name);
    return reinterpret_cast<GLADapiproc>(proc);
}
GLuint shader(const GladGLContext &gl, GLenum type, const char *text)
{
    const GLuint object = gl.CreateShader(type);
    gl.ShaderSource(object, 1, &text, nullptr);
    gl.CompileShader(object);
    GLint ok = 0; gl.GetShaderiv(object, GL_COMPILE_STATUS, &ok);
    if (!ok) { gl.DeleteShader(object); return 0; }
    return object;
}
bool initialize()
{
    if (s_host) return s_host->context == current_context();
    const auto rc = current_context(); const auto dc = current_dc();
    if (!rc || !dc) return false;
    GladGLContext dispatch = {};
    if (!gladLoadGLContext(&dispatch, resolve_gl)) return false;
    auto h = std::make_unique<host>();
    h->context = rc;
    h->device = std::make_unique<host_device>(dc, rc, dispatch);
    h->queue = std::make_unique<opengl::device_context_impl>(h->device.get(), rc);
    h->state = std::make_unique<opengl::state_block>(h->device.get());
    h->state->capture();
    h->swapchain = std::make_unique<opengl::swapchain_impl>(h->device.get(), dc);
    RECT rect = {}; GetClientRect(WindowFromDC(dc), &rect);
    h->window_width = std::max<LONG>(1, rect.right); h->window_height = std::max<LONG>(1, rect.bottom);
    h->device->resize(h->window_width, h->window_height);
    h->queue->update_default_framebuffer(h->window_width, h->window_height);
    h->effects = std::make_unique<runtime>(h->swapchain.get(), h->queue.get(), g_reshade_base_path / L"ReShade.ini", false);
    const bool ok = h->effects->on_init();
    const auto &gl = h->device->_dispatch_table;
    gl.GenFramebuffers(1, &h->read_fbo); gl.GenFramebuffers(1, &h->draw_fbo); gl.GenVertexArrays(1, &h->vao);
    const char *vs = "#version 330\nvoid main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.-1.,0.,1.);}";
    // Work images use ReShade's top-left convention. Preserve original Viewer alpha
    // outside the full runtime, without restricting alpha inside multipass effects.
    const char *fs = "#version 330\nuniform sampler2D processed;uniform sampler2D original;uniform int imageHeight;out vec4 color;void main(){ivec2 p=ivec2(gl_FragCoord.xy);color=vec4(texelFetch(processed,ivec2(p.x,imageHeight-1-p.y),0).rgb,texelFetch(original,p,0).a);}";
    const GLuint v = shader(gl, GL_VERTEX_SHADER, vs), f = shader(gl, GL_FRAGMENT_SHADER, fs);
    h->copy_program = gl.CreateProgram(); gl.AttachShader(h->copy_program, v); gl.AttachShader(h->copy_program, f); gl.LinkProgram(h->copy_program);
    gl.DeleteShader(v); gl.DeleteShader(f);
    GLint linked = 0; gl.GetProgramiv(h->copy_program, GL_LINK_STATUS, &linked);
    h->state->apply();
    if (!ok || !linked) { h->effects->on_reset(); return false; }
    log::message(log::level::info, "SnowPastel explicit OpenGL runtime initialized (automatic graphics hooks disabled).");
    s_host = h.release(); return true;
}
void destroy_work(host &h)
{
    h.device->destroy_resource_view(h.srgb); h.device->destroy_resource_view(h.linear); h.device->destroy_resource(h.work);
    h.work = {}; h.linear = {}; h.srgb = {}; h.width = h.height = 0;
}
}

extern "C" __declspec(dllexport) int SnowPastelReShadePresent()
{
    if (!initialize()) return -1;
    auto &h = *s_host;
    h.state->capture();
    RECT rect = {}; GetClientRect(static_cast<HWND>(h.swapchain->get_hwnd()), &rect);
    if (rect.right > 0 && rect.bottom > 0 && (h.window_width != rect.right || h.window_height != rect.bottom))
    {
        h.effects->on_reset();
        h.window_width = rect.right; h.window_height = rect.bottom;
        h.device->resize(h.window_width, h.window_height);
        h.queue->update_default_framebuffer(h.window_width, h.window_height);
        h.effects->on_init();
    }
    h.effects->on_present(); // Native GUI, loading, input and INI persistence. No world FX here.
    h.state->apply(); return 1;
}

extern "C" __declspec(dllexport) int SnowPastelReShadeWorld(unsigned source, unsigned destination, unsigned width, unsigned height, int capture)
{
    if (!initialize()) return -1;
    auto &h = *s_host; const auto &gl = h.device->_dispatch_table;
    h.state->capture();
    struct restore { host &h; ~restore() { h.state->apply(); } } restore_state{h};
    // The Viewer adapter supplies distinct GL_TEXTURE_2D color targets.
    if (!source || !destination || source == destination || !width || !height) return -5;
    if (h.width != width || h.height != height)
    {
        destroy_work(h);
        const api::resource_desc desc(width, height, 1, 1, api::format::r8g8b8a8_typeless, 1, api::memory_heap::default_, api::resource_usage::render_target | api::resource_usage::shader_resource | api::resource_usage::copy_source | api::resource_usage::copy_dest);
        if (!h.device->create_resource(desc, nullptr, api::resource_usage::render_target, &h.work) ||
            !h.device->create_resource_view(h.work, api::resource_usage::render_target, api::resource_view_desc(api::format::r8g8b8a8_unorm), &h.linear) ||
            !h.device->create_resource_view(h.work, api::resource_usage::render_target, api::resource_view_desc(api::format::r8g8b8a8_unorm_srgb), &h.srgb)) return -6;
        h.width = width; h.height = height;
    }
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, h.read_fbo);
    gl.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, source, 0);
    gl.ReadBuffer(GL_COLOR_ATTACHMENT0);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, h.draw_fbo);
    gl.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, static_cast<GLuint>(h.work.handle), 0);
    gl.DrawBuffer(GL_COLOR_ATTACHMENT0);
    gl.Disable(GL_SCISSOR_TEST); gl.Disable(GL_FRAMEBUFFER_SRGB);
    gl.BlitFramebuffer(0, 0, width, height, 0, height, width, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    h.effects->snowpastel_set_srgb_target(h.srgb);
    const int result = h.effects->snowpastel_render_world(h.linear, capture != 0);
    if (result != 1) return result;
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, h.draw_fbo);
    gl.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, destination, 0);
    gl.DrawBuffer(GL_COLOR_ATTACHMENT0);
    gl.Disable(GL_DEPTH_TEST); gl.Disable(GL_STENCIL_TEST); gl.Disable(GL_BLEND); gl.Disable(GL_CULL_FACE); gl.Disable(GL_SCISSOR_TEST); gl.Disable(GL_FRAMEBUFFER_SRGB);
    gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    gl.Viewport(0, 0, width, height);
    gl.UseProgram(h.copy_program); gl.BindVertexArray(h.vao);
    gl.ActiveTexture(GL_TEXTURE0); gl.BindTexture(GL_TEXTURE_2D, static_cast<GLuint>(h.work.handle)); gl.BindSampler(0, 0);
    gl.ActiveTexture(GL_TEXTURE1); gl.BindTexture(GL_TEXTURE_2D, source); gl.BindSampler(1, 0);
    gl.Uniform1i(gl.GetUniformLocation(h.copy_program, "processed"), 0);
    gl.Uniform1i(gl.GetUniformLocation(h.copy_program, "original"), 1);
    gl.Uniform1i(gl.GetUniformLocation(h.copy_program, "imageHeight"), height);
    gl.DrawArrays(GL_TRIANGLES, 0, 3);
    ++h.renders;
    if (capture) { ++h.captures; log::message(log::level::info, "SnowPastel capture FX applied: %ux%u, render=%llu capture=%llu", width, height, h.renders, h.captures); }
    return 1;
}

extern "C" __declspec(dllexport) void SnowPastelReShadeShutdown()
{
    if (!s_host || s_host->context != current_context()) return;
    auto *h = s_host; s_host = nullptr;
    h->effects->on_reset(); h->effects.reset();
    destroy_work(*h);
    const auto &gl = h->device->_dispatch_table;
    gl.DeleteFramebuffers(1, &h->read_fbo); gl.DeleteFramebuffers(1, &h->draw_fbo); gl.DeleteVertexArrays(1, &h->vao); gl.DeleteProgram(h->copy_program);
    delete h;
}

extern "C" __declspec(dllexport) void SnowPastelReShadeShowOverlay()
{
    if (initialize()) s_host->effects->open_overlay(true, reshade::api::input_source::mouse);
}

extern "C" __declspec(dllexport) void SnowPastelReShadeHideOverlay()
{
    if (s_host) s_host->effects->open_overlay(false, reshade::api::input_source::mouse);
}

extern "C" __declspec(dllexport) int SnowPastelReShadeSetPreset(const char *path)
{
    if (!initialize() || !path) return -1;
    s_host->effects->set_current_preset_path(path);
    return 1;
}

extern "C" __declspec(dllexport) int SnowPastelReShadeSetFloat(const char *effect, const char *name, float value)
{
    if (!s_host) return -1;
    const auto variable = s_host->effects->find_uniform_variable(effect, name);
    if (!variable.handle) return -1;
    s_host->effects->set_uniform_value_float(variable, &value, 1, 0);
    return 1;
}

extern "C" __declspec(dllexport) void SnowPastelReShadeSavePreset()
{
    if (s_host) s_host->effects->save_current_preset();
}

extern "C" __declspec(dllexport) unsigned long long SnowPastelReShadeRevision()
{
    if (!s_host || s_host->effects->is_loading()) return 0;
    unsigned long long hash = s_host->effects->get_effects_state() ? 1469598103934665603ull : 0;
    const auto mix = [](unsigned long long &h, const void *data, size_t size) {
        const auto bytes = static_cast<const unsigned char *>(data);
        for (size_t i = 0; i < size; ++i) { h ^= bytes[i]; h *= 1099511628211ull; }
    };
    struct visitor { unsigned long long *hash; decltype(mix) mix_bytes; } context{&hash, mix};
    s_host->effects->enumerate_uniform_variables(nullptr, [](api::effect_runtime *rt, api::effect_uniform_variable variable, void *data) {
        auto &v = *static_cast<visitor *>(data);
        size_t source_size = 0;
        rt->get_annotation_string_from_uniform_variable(variable, "source", nullptr, &source_size);
        if (source_size > 1) return; // Time, random, frame count etc. are not user edits.
        api::format type; uint32_t rows, columns, array;
        rt->get_uniform_variable_type(variable, &type, &rows, &columns, &array);
        std::vector<float> values(static_cast<size_t>(rows) * columns * std::max(1u, array));
        rt->get_uniform_value_float(variable, values.data(), values.size(), 0);
        v.mix_bytes(*v.hash, &variable.handle, sizeof(variable.handle));
        v.mix_bytes(*v.hash, values.data(), values.size() * sizeof(float));
    }, &context);
    s_host->effects->enumerate_techniques(nullptr, [](api::effect_runtime *rt, api::effect_technique technique, void *data) {
        auto &v = *static_cast<visitor *>(data); const bool enabled = rt->get_technique_state(technique);
        v.mix_bytes(*v.hash, &technique.handle, sizeof(technique.handle)); v.mix_bytes(*v.hash, &enabled, sizeof(enabled));
    }, &context);
    return hash;
}
