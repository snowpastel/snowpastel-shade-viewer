// SnowPastel's explicit OpenGL host adapter. The FX engine and GUI are ReShade's.
// SPDX-License-Identifier: BSD-3-Clause
#include "runtime.hpp"
#include "runtime_internal.hpp"
#include "snowpastel_effect_inputs.hpp"
#include "snowpastel_preset_status.hpp"
#include "snowpastel_explorer_bridge.hpp"
#include "opengl/opengl_impl_device.hpp"
#include "opengl/opengl_impl_device_context.hpp"
#include "opengl/opengl_impl_swapchain.hpp"
#include "opengl/opengl_impl_type_convert.hpp"
#include "opengl/opengl_impl_state_block.hpp"
#include "dll_log.hpp"
#include "ini_file.hpp"
#include <memory>
#include <algorithm>
#include <cstdlib>
#include <set>
#include <fstream>
#include <iomanip>
#include "../ledger.hpp"
#include "../probe_clock.hpp"
#include "../guard_state.hpp"
namespace dual_probe { inline thread_local bool shot_frame=false; }
extern bool resolve_preset_path(std::filesystem::path &,std::error_code &);

// Returns 1 when the entire active effect chain is ready, 0 while loading, and
// a negative value on failure. Never apply a partially prepared chain to a shot.
int reshade::runtime::snowpastel_render_world(api::resource_view rtv, bool capture)
{
    if (!_is_initialized) return 0;
    if (!capture && !dual_probe::shot_frame)
    {
        snowpastel::explorer::effect_roots.clear();
        for (auto path : _effect_search_paths) {
            if (path.filename() == L"**") path = path.parent_path();
            if (path.is_relative()) path = g_reshade_base_path / path;
            snowpastel::explorer::effect_roots.push_back(path.lexically_normal());
        }
        if (!is_loading() && !snowpastel::explorer::commands.empty())
        {
            const auto cmd = std::move(snowpastel::explorer::commands.front());
            snowpastel::explorer::commands.pop_front();
            bool reload = false;
            if (cmd.type == snowpastel::explorer::enable) set_effects_state(cmd.enabled);
            else if (cmd.type == snowpastel::explorer::show_effect) {
                const auto filename=std::filesystem::u8path(cmd.path).filename();
                const auto effect=std::find_if(_effects.begin(),_effects.end(),[&](const auto &e){return e.source_file.filename()==filename;});
                // The native API takes an effect basename, not an absolute path.
                // Keep loaded FX uniforms/history intact when only showing details.
                if (effect!=_effects.end() && effect->skipped) reload_effect_next_frame(filename.u8string().c_str());
                snowpastel::explorer::detail_filter = filename.u8string();
                open_overlay(true, api::input_source::mouse);
            }
            else if (cmd.type == snowpastel::explorer::select_preset) {
                auto path = std::filesystem::u8path(cmd.path);std::error_code ec;
                if (std::filesystem::is_regular_file(path,ec) && resolve_preset_path(path,ec))
                    reload = switch_to_next_preset(path);
            }
            else reload = switch_to_next_preset(_current_preset_path.parent_path(),cmd.type == snowpastel::explorer::previous);
            if (reload) {
                // Same operation as the native preset arrows/file picker. The
                // public set_current_preset_path API saves the previous INI even
                // with AutoSave off, so do not use that API for this UI.
                save_config();load_current_preset();
                _preset_is_modified=false;_show_splash=true;
                snowpastel::preset_status::states[this].notice.clear();
            }
        }
    }
    if (dual_probe::shot_frame)
    {
        // Offscreen frames must never copy/draw the default window or run GUI/input.
        // Trigger the native first-load before incrementing its zero frame count.
        if (_frame_count == 0) update_effects();
        ++_frame_count;
        const auto now = std::chrono::high_resolution_clock::now();
        _last_frame_duration = now - _last_present_time; _last_present_time = now;
        _current_time = std::chrono::system_clock::now();
    }
    if (_frame_count == 0) return 0;
    if (std::getenv("SNOWPASTEL_DEPTH_FIXED_TIME")) {
        _last_frame_duration=std::chrono::milliseconds(16);
        _last_present_time=_start_time+std::chrono::milliseconds(16*_frame_count);
        _current_time=std::chrono::system_clock::time_point(std::chrono::milliseconds(16*_frame_count));
        std::srand(12345+static_cast<unsigned>(_frame_count));
    }

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    const auto resource = _device->get_resource_from_view(rtv);
    const auto desc = _device->get_resource_desc(resource);
    const bool active_only = std::getenv("SNOWPASTEL_REPAIR_ACTIVE_ONLY") != nullptr;
    std::set<size_t> requested;
    size_t permutation = std::numeric_limits<size_t>::max();
    for (;;)
    {
        update_effects();
        if (!is_loading())
        {
            snowpastel::preset_status::states[this].incomplete = _preset_is_incomplete;
            permutation = add_effect_permutation(desc.texture.width, desc.texture.height,
                desc.texture.format, _effect_permutations[0].stencil_format, api::color_space::unknown);
            if (permutation == std::numeric_limits<size_t>::max()) return -2;
            // Keep an explicitly incomplete active preset a failure. Validate
            // filename as well as technique name (upstream checks name only).
            if (active_only && _effects_enabled && !std::getenv("SNOWPASTEL_DEPTH_NATIVE_PRESETS"))
            {
                if (_preset_is_incomplete) return -3;
                std::vector<std::string> expected;
                ini_file::load_cache(_current_preset_path).get({}, "Techniques", expected);
                for (const auto &key : expected)
                {
                    const auto at = key.find('@');
                    const auto it = std::find_if(_techniques.begin(), _techniques.end(), [&](const technique &t) {
                        return t.name == key.substr(0, at) &&
                            (at == std::string::npos || _effects[t.effect_index].source_file.filename().u8string() == key.substr(at + 1));
                    });
                    if (it == _techniques.end() || !_effects[it->effect_index].compiled) return -3;
                }
            }
            // Follow native selection; retain native warnings for unknown names/files.
            // An existing requested effect which fails compilation is still a terminal error.
            if (active_only && _effects_enabled && std::getenv("SNOWPASTEL_DEPTH_NATIVE_PRESETS")) {
                std::vector<std::string> expected;
                ini_file::load_cache(_current_preset_path).get({},"Techniques",expected);
                for(const auto &key:expected) {
                    const auto at=key.find('@');if(at==std::string::npos) continue;
                    auto effect=std::find_if(_effects.begin(),_effects.end(),[&](const auto &e) {
                        return e.source_file.filename().u8string()==key.substr(at+1);
                    });
                    if(effect!=_effects.end() && !effect->compiled && !effect->skipped) {
                        log::message(log::level::error,"DepthProbe: requested existing FX failed compilation: %s",key.c_str());return -3;
                    }
                }
            }
            std::set<size_t> requested_in_this_scan;
            bool ready = true;
            for (size_t index : _technique_sorting)
            {
                const auto &tech = _techniques[index];
                if (!tech.enabled || !_effects_enabled || (capture && !tech.enabled_in_screenshot)) continue;
                if (const auto missing=snowpastel::missing_input(_effects[tech.effect_index],tech,permutation,[this](const auto &semantic) {
                        const auto it=_texture_semantic_bindings.find(semantic);
                        return it!=_texture_semantic_bindings.end() && it->second.first!=0;
                    });!missing.empty()) {
                    log::message(log::level::error,"PresetProbe: required input '%.*s' missing for '%s@%s'.",int(missing.size()),missing.data(),tech.name.c_str(),_effects[tech.effect_index].source_file.filename().u8string().c_str());
                    return -7;
                }
                if (permutation >= tech.permutations.size() || !tech.permutations[permutation].created)
                {
                    ready = false;
                    if (active_only && !_effects[tech.effect_index].compiled) return -3;
                    if (active_only && requested_in_this_scan.insert(tech.effect_index).second &&
                        !requested.insert(tech.effect_index).second) return -3;
                    const auto request = std::make_pair(tech.effect_index, permutation);
                    if (std::find(_reload_required_effects.begin(), _reload_required_effects.end(), request) == _reload_required_effects.end())
                        _reload_required_effects.push_back(request);
                }
            }
            if (!active_only && (!_last_reload_successful || _preset_is_incomplete)) return -3;
            if (active_only && ready)
            {
                // A loaded-but-failed inactive effect must not block a healthy
                // chain. Every image required by an active effect must be loaded.
                for (size_t index : _technique_sorting)
                {
                    const auto &tech = _techniques[index];
                    if (!tech.enabled || !_effects_enabled || (capture && !tech.enabled_in_screenshot)) continue;
                    for (const auto &tex : _textures)
                        if (tex.semantic.empty() && !tex.annotation_as_string("source").empty() &&
                            std::find(tex.shared.begin(), tex.shared.end(), tech.effect_index) != tex.shared.end() && !tex.loaded)
                        {
                            log::message(log::level::error, "RepairProbe: active technique '%s' has unloaded image '%s'.", tech.name.c_str(), tex.unique_name.c_str());
                            return -8;
                        }
                }
            }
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
    unsigned long long generation=0;
    HGLRC context = nullptr;
    std::unique_ptr<host_device> device;
    std::unique_ptr<opengl::device_context_impl> queue;
    std::unique_ptr<opengl::swapchain_impl> swapchain;
    std::unique_ptr<runtime> effects;
    std::unique_ptr<state_probe::state_block> state;
    api::resource depth={};api::resource_view depth_srv={};
    unsigned depth_width=0,depth_height=0;
    api::resource work = {};
    api::resource_view linear = {}, srgb = {};
    GLuint read_fbo = 0, draw_fbo = 0, vao = 0, copy_program = 0, depth_program = 0;
    unsigned width = 0, height = 0, window_width = 0, window_height = 0;
    unsigned long long renders = 0, captures = 0;
};
// Explicitly destroyed by the host while its GL context is current, not DllMain.
host *s_host = nullptr, *s_shot = nullptr;
unsigned long long next_generation=0;
std::filesystem::path shot_config_path,shot_preset_path;
unsigned job_width=0,job_height=0;
unsigned long long job_id=0;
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
bool initialize_slot(host *&slot, const std::filesystem::path &config, unsigned fixed_w=0, unsigned fixed_h=0)
{
    if (slot) return slot->context == current_context();
    const auto rc = current_context(); const auto dc = current_dc();
    if (!rc || !dc) return false;
    GladGLContext dispatch = {};
    if (!gladLoadGLContext(&dispatch, resolve_gl)) return false;
    auto h = std::make_unique<host>();
    h->generation=++next_generation;
    h->context = rc;
    h->device = std::make_unique<host_device>(dc, rc, dispatch);
    h->queue = std::make_unique<opengl::device_context_impl>(h->device.get(), rc);
    h->state = std::make_unique<state_probe::state_block>(h->device.get());
    h->state->capture();
    h->swapchain = std::make_unique<opengl::swapchain_impl>(h->device.get(), dc);
    RECT rect = {}; GetClientRect(WindowFromDC(dc), &rect);
    h->window_width = std::max<LONG>(1, rect.right); h->window_height = std::max<LONG>(1, rect.bottom);
    if (fixed_w && fixed_h) { h->window_width=fixed_w; h->window_height=fixed_h; }
    h->device->resize(h->window_width, h->window_height);
    h->queue->update_default_framebuffer(h->window_width, h->window_height);
    h->effects = std::make_unique<runtime>(h->swapchain.get(), h->queue.get(), config, false);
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
    if (!ok || !linked)
    {
        h->effects->on_reset();h->effects.reset();
        gl.DeleteFramebuffers(1,&h->read_fbo);gl.DeleteFramebuffers(1,&h->draw_fbo);
        gl.DeleteVertexArrays(1,&h->vao);gl.DeleteProgram(h->copy_program);if(h->depth_program)gl.DeleteProgram(h->depth_program);
        return false;
    }
    log::message(log::level::info, "SnowPastel explicit OpenGL runtime initialized (automatic graphics hooks disabled).");
    slot = h.release(); return true;
}
bool initialize() { return initialize_slot(s_host, g_reshade_base_path / L"ReShade.ini"); }
void destroy_work(host &h)
{
    h.device->destroy_resource_view(h.srgb); h.device->destroy_resource_view(h.linear); h.device->destroy_resource(h.work);
    h.work = {}; h.linear = {}; h.srgb = {}; h.width = h.height = 0;
}
void release_depth_image(host &h)
{
    h.device->destroy_resource_view(h.depth_srv);h.device->destroy_resource(h.depth);
    h.depth={};h.depth_srv={};h.depth_width=h.depth_height=0;
}
void destroy_depth(host &h)
{
    h.effects->update_texture_bindings("DEPTH",{},{});release_depth_image(h);
}
void dispose_slot(host *&slot)
{
    if (!slot) return;
    auto *h=slot;slot=nullptr;
    if (h == s_host || !s_host) { snowpastel::explorer::commands.clear();snowpastel::explorer::effect_roots.clear();snowpastel::explorer::detail_filter.clear(); }
    h->queue->wait_idle();
    snowpastel::preset_status::states.erase(h->effects.get());
    state_probe::clocks.erase(h->effects.get());state_probe::rngs.erase(h->effects.get());
    h->effects->on_reset();h->effects.reset();release_depth_image(*h);destroy_work(*h);
    const auto &gl=h->device->_dispatch_table;
    gl.DeleteFramebuffers(1,&h->read_fbo);gl.DeleteFramebuffers(1,&h->draw_fbo);
    gl.DeleteVertexArrays(1,&h->vao);gl.DeleteProgram(h->copy_program);if(h->depth_program)gl.DeleteProgram(h->depth_program);
    delete h;
}
void end_shot()
{
    if (s_host)
    {
        s_host->state->capture();dispose_slot(s_shot);s_host->state->apply();
    }
    else dispose_slot(s_shot);
    // Only job-owned INI entries: global clearing would invalidate preview's data.
    for (const auto &path:{shot_config_path,shot_preset_path})
        if (!path.empty()) { reshade::ini_file::flush_cache(path);reshade::ini_file::clear_cache(path); }
    shot_config_path.clear();shot_preset_path.clear();
    job_id=0;job_width=job_height=0;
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

static int render_world_impl(host &h, unsigned source, unsigned destination, unsigned width, unsigned height, int capture)
{
    const auto &gl = h.device->_dispatch_table;
    h.state->capture();
    struct restore { host &h; ~restore() { h.state->apply(); } } restore_state{h};
    // The Viewer adapter supplies distinct GL_TEXTURE_2D color targets.
    if (!source || !destination || source == destination || !width || !height) return -5;
    if(h.depth!=0 && (h.depth_width!=width || h.depth_height!=height)) return -9;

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

static int render_world(host &h, unsigned source, unsigned destination, unsigned width, unsigned height, int capture)
{
    const int result = render_world_impl(h, source, destination, width, height, capture);
    auto &status = snowpastel::preset_status::states[h.effects.get()];
    if (!capture) status.render_result = result;
    else if (s_host && result != 0) snowpastel::preset_status::states[s_host->effects.get()].capture(result);
    return result;
}

// Read-only diagnostics for the isolated GPU regression tests.
extern "C" __declspec(dllexport) int SnowPastelPresetStatus(int field)
{
    if (!s_host) return -100;
    const auto &s = snowpastel::preset_status::states[s_host->effects.get()];
    return field == 0 ? s.render_result : field == 1 ? s.capture_result : field == 3 ? int(s.incomplete) : int(snowpastel::preset_status::states.size());
}

extern "C" __declspec(dllexport) int SnowPastelReShadeWorld(unsigned source, unsigned destination, unsigned width, unsigned height, int capture)
{
    if (!initialize()) return -1;
    return render_world(*s_host,source,destination,width,height,capture);
}
extern "C" __declspec(dllexport) void SnowPastelReShadeShutdown()
{
    if (!s_host || s_host->context!=current_context()) return;
    end_shot();dispose_slot(s_host);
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

// Test-only explicit reload; never shipped to the Viewer in this experiment.
extern "C" __declspec(dllexport) int SnowPastelRepairReload()
{
    if (!s_host) return -1;
    s_host->effects->reload_effect_next_frame(nullptr);
    return 1;
}
extern "C" __declspec(dllexport) int SnowPastelRepairEffectsEnabled(int enabled)
{
    if (!s_host) return -1;
    s_host->effects->set_effects_state(enabled != 0);
    return 1;
}

// Test-only explicit shot owner; preview runtime is never reset here.
extern "C" __declspec(dllexport) int SnowPastelDualBegin(unsigned long long id, unsigned w, unsigned h, const char *config_path, const char *source_preset)
{
    if (!id || !w || !h || !config_path || job_id || !s_host || s_host->context!=current_context()) return -10;
    if (!source_preset && s_host->effects->is_loading()) return -11;
    const auto config=std::filesystem::u8path(config_path);
    const auto preset=config.parent_path()/L"Working.ini";
    std::error_code ec;
    if (source_preset)
    {
        std::filesystem::copy_file(std::filesystem::u8path(source_preset),preset,std::filesystem::copy_options::overwrite_existing,ec);
        if (ec) return -5;
    }
    else
    {
        s_host->effects->export_current_preset(preset.u8string().c_str());
        reshade::ini_file::flush_cache(preset);
    }
    shot_config_path=config;shot_preset_path=preset;
    auto &ini=reshade::ini_file::load_cache(config);
    ini.set("GENERAL","PresetPath",preset.u8string());
    ini.set("GENERAL","StartupPresetPath",preset.u8string());
    ini.set("GENERAL","PresetTransitionDuration",0);
    reshade::ini_file::flush_cache(config);
    s_host->state->capture();
    // Keep at least the upstream initialization minimum for tiny test shots.
    const bool ok=initialize_slot(s_shot,config,std::max(160u,w),std::max(120u,h));
    s_host->state->apply();
    if (!ok) { end_shot();return -1; }
    s_shot->effects->set_effects_state(s_host->effects->get_effects_state());
    s_shot->effects->open_overlay(false,reshade::api::input_source::mouse);
    job_id=id;job_width=w;job_height=h;
    return 1;
}
extern "C" __declspec(dllexport) int SnowPastelDualWorld(unsigned source, unsigned destination, unsigned width, unsigned height)
{
    if (!s_host || s_host->context!=current_context()) return -10;
    if (!s_shot || !job_id || width!=job_width || height!=job_height) return -10;
    dual_probe::shot_frame=true;
    const int status=render_world(*s_shot,source,destination,width,height,1);
    dual_probe::shot_frame=false;
    // Every terminal render error releases the entire shot owner immediately.
    if (status<0) end_shot();
    return status;
}
extern "C" __declspec(dllexport) int SnowPastelDualEnd()
{
    if (!s_host || s_host->context!=current_context()) return -10;
    end_shot();return 1; // Idempotent, including cleanup after an auto-aborted shot.
}
extern "C" __declspec(dllexport) void SnowPastelDualIdentity(unsigned long long *out)
{
    out[0]=s_host?s_host->generation:0;out[1]=s_shot?s_shot->generation:0;
    out[2]=s_host?reinterpret_cast<uintptr_t>(s_host->effects.get()):0;
    out[3]=s_shot?reinterpret_cast<uintptr_t>(s_shot->effects.get()):0;out[4]=job_id;
}
extern "C" __declspec(dllexport) void SnowPastelDualOwnerStats(int slot, unsigned long long *out)
{
    std::lock_guard<std::mutex> lock(lifecycle_probe::mutex);
    const void *owner=slot==1?(s_host?s_host->device.get():nullptr):(s_shot?s_shot->device.get():nullptr);
    out[0]=out[1]=0;
    if (!owner) return;
    for (const auto &[handle,size]:lifecycle_probe::resources)
        if(lifecycle_probe::owners.at(handle)==owner) { ++out[0];out[1]+=size; }
}
extern "C" __declspec(dllexport) int SnowPastelDualCached(const char *path)
{
    return path && reshade::ini_file::find_cache(std::filesystem::u8path(path))!=nullptr;
}
extern "C" __declspec(dllexport) int SnowPastelLifecycleExport(const char *path)
{
    if (!s_host || !path || s_host->effects->is_loading()) return -1;
    s_host->effects->export_current_preset(path);
    reshade::ini_file::flush_cache(std::filesystem::u8path(path));
    return 1;
}
extern "C" __declspec(dllexport) void SnowPastelLifecycleBudget(unsigned long long bytes)
{
    std::lock_guard<std::mutex> lock(lifecycle_probe::mutex);
    lifecycle_probe::budget=bytes;
}
extern "C" __declspec(dllexport) void SnowPastelLifecycleStats(unsigned long long *out)
{
    std::lock_guard<std::mutex> lock(lifecycle_probe::mutex);
    out[0]=lifecycle_probe::resources.size();out[1]=lifecycle_probe::bytes;
    out[2]=lifecycle_probe::peak;out[3]=lifecycle_probe::made;
    out[4]=lifecycle_probe::freed;out[5]=lifecycle_probe::denied;out[6]=lifecycle_probe::budget;
}

extern "C" __declspec(dllexport) int SnowPastelStateClock(int shot,unsigned frame,float milliseconds,int random)
{
    auto *h=shot?s_shot:s_host;if(!h) return -10;
    state_probe::clocks[h->effects.get()]={frame,milliseconds,random};return 1;
}

extern "C" __declspec(dllexport) unsigned long long SnowPastelStateDispatches() { return state_probe::dispatch_calls; }
extern "C" __declspec(dllexport) int SnowPastelStateUnfix(int shot) {
    auto *h=shot?s_shot:s_host;if(!h) return -10;snowpastel::preset_status::states.erase(h->effects.get());
    state_probe::clocks.erase(h->effects.get());return 1;
}
extern "C" __declspec(dllexport) int SnowPastelStateSeed(int slot,unsigned seed) {
    if(slot<0) {std::srand(seed);return 1;}
    auto *h=slot?s_shot:s_host;if(!h) return -10;state_probe::rngs[h->effects.get()].seed(seed);return 1;
}
extern "C" __declspec(dllexport) int SnowPastelStateRandom(int shot) {
    auto *h=shot?s_shot:s_host;if(!h) return -1000;
    auto v=h->effects->find_uniform_variable("TAA.fx","random");if(!v.handle) return -1001;
    int value;h->effects->get_uniform_value_int(v,&value,1,0);return value;
}

extern "C" __declspec(dllexport) int SnowPastelPresetDump(int shot,const char *path)
{
    auto *h=shot?s_shot:s_host;if(!h || !path || h->effects->is_loading()) return -1;
    std::ofstream out(std::filesystem::u8path(path));out<<std::setprecision(9);
    h->effects->enumerate_techniques(nullptr,[](reshade::api::effect_runtime *rt,reshade::api::effect_technique t,void *user) {
        auto &o=*static_cast<std::ofstream *>(user);char fx[512],name[512];
        rt->get_technique_effect_name(t,fx);rt->get_technique_name(t,name);
        o<<"T\t"<<name<<"@"<<fx<<"\t"<<rt->get_technique_state(t)<<"\n";
    },&out);
    h->effects->enumerate_uniform_variables(nullptr,[](reshade::api::effect_runtime *rt,reshade::api::effect_uniform_variable v,void *user) {
        auto &o=*static_cast<std::ofstream *>(user);char fx[512],name[512],source[128];
        rt->get_uniform_variable_effect_name(v,fx);rt->get_uniform_variable_name(v,name);
        size_t source_size=sizeof(source);source[0]=0;rt->get_annotation_string_from_uniform_variable(v,"source",source,&source_size);
        if(source[0]) return;
        reshade::api::format type;uint32_t rows,cols,array;rt->get_uniform_variable_type(v,&type,&rows,&cols,&array);
        std::vector<float> values(size_t(rows)*cols*std::max(1u,array));rt->get_uniform_value_float(v,values.data(),values.size(),0);
        o<<"U\t"<<fx<<"\t"<<name<<"\t";
        for(float x:values)o<<x<<",";o<<"\n";
    },&out);
    return out?1:-1;
}

// The caller owns source R32F raw depth. Copy/flip into a job-owned shader image.
extern "C" __declspec(dllexport) int SnowPastelDepthSet(int shot,unsigned source,unsigned width,unsigned height)
{
    auto *h=shot?s_shot:s_host;
    if(!h || h->context!=current_context() || !source || !width || !height) return -9;
    if(shot && (width!=job_width || height!=job_height)) return -9;
    const auto &gl=h->device->_dispatch_table;h->state->capture();
    struct restore {host *h;~restore(){h->state->apply();}} restore_state{h};
    if(!gl.IsTexture(source)) return -9;
    gl.BindTexture(GL_TEXTURE_2D,source);
    GLint w=0,hh=0,format=0;
    gl.GetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&w);
    gl.GetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&hh);
    gl.GetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&format);
    if(w!=width || hh!=height || format!=GL_R32F) return -9;
    api::resource resource=h->depth;api::resource_view view=h->depth_srv;
    const bool replace=!resource.handle || h->depth_width!=width || h->depth_height!=height;
    if(replace) {
        resource={};view={};
        const api::resource_desc desc(width,height,1,1,api::format::r32_float,1,api::memory_heap::default_,api::resource_usage::render_target|api::resource_usage::shader_resource|api::resource_usage::copy_dest);
        if(!h->device->create_resource(desc,nullptr,api::resource_usage::copy_dest,&resource)) return -6;
        if(!h->device->create_resource_view(resource,api::resource_usage::shader_resource,api::resource_view_desc(api::format::r32_float),&view)) {
            h->device->destroy_resource(resource);return -6;
        }
    }
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER,h->read_fbo);
    gl.FramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,source,0);gl.ReadBuffer(GL_COLOR_ATTACHMENT0);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER,h->draw_fbo);
    gl.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,static_cast<GLuint>(resource.handle),0);gl.DrawBuffer(GL_COLOR_ATTACHMENT0);
    gl.Disable(GL_SCISSOR_TEST);gl.Disable(GL_FRAMEBUFFER_SRGB);
    gl.BlitFramebuffer(0,0,width,height,0,height,width,0,GL_COLOR_BUFFER_BIT,GL_NEAREST);
    if(replace) {h->queue->wait_idle();destroy_depth(*h);}
    h->depth=resource;h->depth_srv=view;h->depth_width=width;h->depth_height=height;
    h->effects->update_texture_bindings("DEPTH",view,view);
    return 1;
}
extern "C" __declspec(dllexport) int SnowPastelDepthClear(int shot)
{
    auto *h=shot?s_shot:s_host;if(!h || h->context!=current_context()) return -9;
    h->state->capture();h->queue->wait_idle();destroy_depth(*h);h->state->apply();return 1;
}
extern "C" __declspec(dllexport) unsigned SnowPastelDepthTexture(int shot)
{
    auto *h=shot?s_shot:s_host;return h?static_cast<unsigned>(h->depth.handle):0;
}

// Viewer boundary: opaque/cutout scene depth, before HUD/UI; no fixed test clock.
// Convert the actual perspective coefficients to ReShade's conventional depth.
// GetLinearizedDepth then returns view-Z/1000, clamped beyond 1000 meters.
static int viewer_depth(host &h,unsigned source,unsigned width,unsigned height,float a,float b)
{
    if(!source || !width || !height || !(a < -1.f) || !(b < 0.f)) return -9;
    const auto &gl=h.device->_dispatch_table;h.state->capture();
    struct restore{host &h;~restore(){h.state->apply();}} restore_state{h};
    gl.ActiveTexture(GL_TEXTURE0);gl.BindTexture(GL_TEXTURE_2D,source);
    GLint w=0,hh=0,format=0;
    gl.GetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_WIDTH,&w);
    gl.GetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_HEIGHT,&hh);
    gl.GetTexLevelParameteriv(GL_TEXTURE_2D,0,GL_TEXTURE_INTERNAL_FORMAT,&format);
    if(w!=width || hh!=height || (format!=GL_DEPTH_COMPONENT32F && format!=GL_DEPTH_COMPONENT24 &&
        format!=GL_DEPTH_COMPONENT16 && format!=GL_DEPTH24_STENCIL8 && format!=GL_DEPTH32F_STENCIL8)) return -9;
    if(!h.depth_program) {
        const char *vs="#version 330\nvoid main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.-1.,0.,1.);}";
        const char *fs="#version 330\nuniform sampler2D originalDepth;uniform int imageHeight;uniform vec2 projection;out float depth;void main(){ivec2 p=ivec2(gl_FragCoord.xy);float d=texelFetch(originalDepth,ivec2(p.x,imageHeight-1-p.y),0).r;float z=abs(projection.y/(2.*d-1.+projection.x));float l=clamp(z/1000.,0.,1.);depth=d>=1.?1.:1000.*l/(1.+999.*l);}";
        const auto v=shader(gl,GL_VERTEX_SHADER,vs),f=shader(gl,GL_FRAGMENT_SHADER,fs);
        h.depth_program=gl.CreateProgram();gl.AttachShader(h.depth_program,v);gl.AttachShader(h.depth_program,f);gl.LinkProgram(h.depth_program);
        gl.DeleteShader(v);gl.DeleteShader(f);GLint ok=0;gl.GetProgramiv(h.depth_program,GL_LINK_STATUS,&ok);
        if(!ok)return -1;
    }
    if(!h.depth.handle || h.depth_width!=width || h.depth_height!=height) {
        api::resource image={};api::resource_view view={};
        const api::resource_desc desc(width,height,1,1,api::format::r32_float,1,api::memory_heap::default_,api::resource_usage::render_target|api::resource_usage::shader_resource|api::resource_usage::copy_dest);
        if(!h.device->create_resource(desc,nullptr,api::resource_usage::render_target,&image))return -6;
        if(!h.device->create_resource_view(image,api::resource_usage::shader_resource,api::resource_view_desc(api::format::r32_float),&view)) {h.device->destroy_resource(image);return -6;}
        h.effects->update_texture_bindings("DEPTH",view,view);release_depth_image(h);
        h.depth=image;h.depth_srv=view;h.depth_width=width;h.depth_height=height;
        log::message(log::level::info,"ViewerDepth: %ux%u format=0x%x projection=%g,%g owner=%llu",width,height,format,a,b,h.generation);
    }
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER,h.draw_fbo);
    gl.FramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,static_cast<GLuint>(h.depth.handle),0);
    gl.DrawBuffer(GL_COLOR_ATTACHMENT0);
    if(gl.CheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return -9;
    gl.Disable(GL_DEPTH_TEST);gl.Disable(GL_STENCIL_TEST);gl.Disable(GL_BLEND);gl.Disable(GL_CULL_FACE);gl.Disable(GL_SCISSOR_TEST);gl.Disable(GL_FRAMEBUFFER_SRGB);
    gl.ColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);gl.Viewport(0,0,width,height);
    gl.UseProgram(h.depth_program);gl.BindVertexArray(h.vao);
    gl.ActiveTexture(GL_TEXTURE0);gl.BindTexture(GL_TEXTURE_2D,source);gl.BindSampler(0,0);
    gl.Uniform1i(gl.GetUniformLocation(h.depth_program,"originalDepth"),0);
    gl.Uniform1i(gl.GetUniformLocation(h.depth_program,"imageHeight"),height);
    gl.Uniform2f(gl.GetUniformLocation(h.depth_program,"projection"),a,b);
    gl.DrawArrays(GL_TRIANGLES,0,3);return 1;
}
extern "C" __declspec(dllexport) int SnowPastelViewerWorldDepth(unsigned source,unsigned destination,unsigned depth,unsigned w,unsigned h,float a,float b,int capture)
{
    if(!initialize())return -1;
    if(capture && !s_shot) {
        const auto folder=g_reshade_base_path/L"capture";
        std::error_code ec;std::filesystem::create_directories(folder,ec);
        const auto config=folder/L"ReShade.ini";
        std::filesystem::copy_file(g_reshade_base_path/L"ReShade.ini",config,std::filesystem::copy_options::overwrite_existing,ec);
        if(ec)return -5;
        static unsigned long long id=0;
        const int result=SnowPastelDualBegin(++id,w,h,config.u8string().c_str(),nullptr);
        if(result!=1)return result;
    }
    auto *slot=capture?s_shot:s_host;
    const int bound=viewer_depth(*slot,depth,w,h,a,b);
    if(bound!=1){
        if(capture) { snowpastel::preset_status::states[s_host->effects.get()].capture(bound); end_shot(); }
        else snowpastel::preset_status::states[s_host->effects.get()].render_result=bound;
        return bound;
    }
    return capture?SnowPastelDualWorld(source,destination,w,h):render_world(*s_host,source,destination,w,h,0);
}
extern "C" __declspec(dllexport) void SnowPastelViewerEndCapture()
{
    if(!s_host)return;
    end_shot();
    log::message(log::level::info,"ViewerCapture: ended; preview owner=%llu; capture owner=0",s_host->generation);
}

extern "C" __declspec(dllexport) int SnowPastelExplorerState()
{
    if (!s_host) return 0;
    return 1 | (s_host->effects->is_loading()?2:0) | (s_host->effects->get_effects_state()?4:0) |
        (snowpastel::explorer::commands.empty()?0:8);
}
extern "C" __declspec(dllexport) int SnowPastelExplorerPath(int field,int index,char *buffer,unsigned capacity)
{
    if (!s_host) return -1;
    std::string value;
    if (field==0) {
        size_t size=0;s_host->effects->get_current_preset_path(nullptr,&size);
        std::vector<char> text(size);s_host->effects->get_current_preset_path(text.data(),&size);value=text.data();
    }
    else if (field==1 && index==0) value=(g_reshade_base_path/L"library"/L"presets").u8string();
    else if (field==2 && index>=0 && size_t(index)<snowpastel::explorer::effect_roots.size()) value=snowpastel::explorer::effect_roots[index].u8string();
    else return -1;
    if (buffer && capacity) { const auto n=std::min(value.size(),size_t(capacity-1));std::memcpy(buffer,value.data(),n);buffer[n]=0; }
    return int(value.size()+1);
}
extern "C" __declspec(dllexport) int SnowPastelExplorerIsPreset(const char *path)
{
    if (!path) return 0;
    auto p=std::filesystem::u8path(path);std::error_code ec;
    return std::filesystem::is_regular_file(p,ec) && resolve_preset_path(p,ec);
}
extern "C" __declspec(dllexport) int SnowPastelExplorerCommand(int type,const char *path,int enabled)
{
    if (!s_host || type<1 || type>5) return -1;
    if (type==snowpastel::explorer::select_preset && !SnowPastelExplorerIsPreset(path)) return -2;
    if (type==snowpastel::explorer::show_effect) {
        if (!path) return -2;
        std::error_code ec;const auto p=std::filesystem::u8path(path);
        if (p.extension()!=L".fx" || !std::filesystem::is_regular_file(p,ec)) return -2;
    }
    return snowpastel::explorer::enqueue({type,path?path:"",enabled!=0}) ? 1 : -3;
}
