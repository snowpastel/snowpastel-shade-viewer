// SnowPastel FX experiment. SPDX-License-Identifier: LGPL-2.1-only
#include "compiler.h"
#include "effect_codegen.hpp"
#include "effect_parser.hpp"
#include "effect_preprocessor.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

bool snowpastel_fx::compile(const std::filesystem::path& file, Effect& output, std::string& error, const Options& options)
{
    output = {};
    error.clear();
    try
    {
        std::error_code ec;
        const auto length = std::filesystem::file_size(file, ec);
        if (ec || length == 0 || length > 1024 * 1024)
        { error = "FX file missing, empty, or larger than 1 MiB"; return false; }
        if (!options.width || !options.height || options.width > 65536 || options.height > 65536)
        { error = "Invalid world target dimensions"; return false; }
        if (options.color_bit_depth != 8 && options.color_bit_depth != 16)
        { error = "Only RGBA8/RGBA16F world targets are supported"; return false; }
        reshadefx::preprocessor pp;
        if (!options.include_path.empty()) pp.add_include_path(options.include_path);
        if (options.reshade_mode)
        {
            pp.add_macro_definition("__RESHADE__", "60800");
            pp.add_macro_definition("__RENDERER__", "0x14300");
            pp.add_macro_definition("BUFFER_WIDTH", std::to_string(options.width));
            pp.add_macro_definition("BUFFER_HEIGHT", std::to_string(options.height));
            pp.add_macro_definition("BUFFER_RCP_WIDTH", "(1.0 / BUFFER_WIDTH)");
            pp.add_macro_definition("BUFFER_RCP_HEIGHT", "(1.0 / BUFFER_HEIGHT)");
            pp.add_macro_definition("BUFFER_COLOR_BIT_DEPTH", std::to_string(options.color_bit_depth));
            pp.add_macro_definition("BUFFER_COLOR_FORMAT", options.color_bit_depth == 16 ? "10" : "28");
            pp.add_macro_definition("BUFFER_COLOR_SPACE", "0");
        }
        if (!pp.append_file(file)) { error = pp.errors(); return false; }
        // Same vertex conversion as ReShade's OpenGL backend. No FX rewrite.
        std::unique_ptr<reshadefx::codegen> backend(
            reshadefx::create_codegen_glsl(false, false, false, false, options.reshade_mode));
        reshadefx::parser parser;
        if (!parser.parse(pp.output(), backend.get()))
        { error = pp.errors() + parser.errors(); return false; }
        const auto& module = backend->module();
        const auto unsupported = [&error](const char* reason) { error = std::string("Unsupported FX: ") + reason; return false; };
        if (module.techniques.size() != 1 || module.techniques[0].passes.size() != 1)
            return unsupported("exactly one technique and one pass required");
        const auto& pass = module.techniques[0].passes[0];
        if (pass.vs_entry_point.empty() || pass.ps_entry_point.empty() || !pass.cs_entry_point.empty() ||
            pass.stencil_enable || pass.srgb_write_enable || pass.clear_render_targets ||
            (!options.reshade_mode && pass.generate_mipmaps) ||
            pass.topology != reshadefx::primitive_topology::triangle_list || pass.num_vertices != 3 ||
            pass.viewport_width || pass.viewport_height || !pass.storage_bindings.empty() || !module.storages.empty())
            return unsupported("only a full-screen three-vertex VS/PS pass without extra states is supported");
        for (int i = 0; i < 8; ++i)
            if (!pass.render_target_names[i].empty() || pass.blend_enable[i] || pass.render_target_write_mask[i] != 0xF)
                return unsupported("render targets, blending, or color masks are not supported");
        // ReShade.fxh also declares DEPTH. Only bind active resources; reject
        // active DEPTH instead of substituting a fake depth image.
        if (pass.texture_bindings.size() != 1 || pass.sampler_bindings.size() != 1 ||
            pass.texture_bindings[0].entry_point_binding != 0 || pass.texture_bindings[0].srgb ||
            pass.sampler_bindings[0].entry_point_binding != 0 ||
            pass.texture_bindings[0].index != pass.sampler_bindings[0].index ||
            pass.texture_bindings[0].index >= module.samplers.size())
            return unsupported("one active COLOR sampler at binding zero required");
        const auto& sampler = module.samplers[pass.sampler_bindings[0].index];
        const auto texture = std::find_if(module.textures.begin(), module.textures.end(),
            [&sampler](const auto& t) { return t.unique_name == sampler.texture_name; });
        if (texture == module.textures.end() || texture->semantic != "COLOR" ||
            texture->type != reshadefx::texture_type::texture_2d || texture->storage_access || texture->levels != 1)
            return unsupported("active input must be a single-level COLOR texture");
        const bool linear = sampler.filter == reshadefx::filter_mode::min_mag_mip_linear ||
                            sampler.filter == reshadefx::filter_mode::min_mag_linear_mip_point;
        if (sampler.srgb || (!linear && sampler.filter != reshadefx::filter_mode::min_mag_mip_point) ||
            (!options.reshade_mode && linear) || sampler.lod_bias != 0.f || sampler.min_lod > 0 || sampler.max_lod < 0 ||
            sampler.address_u != reshadefx::texture_address_mode::clamp ||
            sampler.address_v != reshadefx::texture_address_mode::clamp ||
            sampler.address_w != reshadefx::texture_address_mode::clamp)
            return unsupported("only non-sRGB point/linear clamp COLOR sampling at level zero is supported");
        if (!options.reshade_mode && (module.textures.size() != 1 || module.samplers.size() != 1 || module.uniforms.size() != 1))
            return unsupported("legacy mode requires one texture, sampler and Strength uniform");
        if (module.uniforms.empty() || module.uniforms.size() > 32 || !module.spec_constants.empty() || module.total_uniform_size > 65536)
            return unsupported("one to 32 initialized float uniforms required");
        Effect compiled;
        compiled.uniform_size = module.total_uniform_size;
        compiled.uniform_defaults.resize(module.total_uniform_size, 0);
        for (const auto& uniform : module.uniforms)
        {
            if (uniform.type.base != reshadefx::type::t_float || uniform.type.cols != 1 || uniform.type.is_array() ||
                uniform.type.rows < 1 || uniform.type.rows > 4 || !uniform.has_initializer_value ||
                uniform.offset + uniform.type.rows * sizeof(float) > module.total_uniform_size)
                return unsupported("uniforms must be finite initialized float1..4, without arrays or matrices");
            for (const auto& annotation : uniform.annotations)
                if (annotation.name == "source") return unsupported("special uniform sources are not supported");
            Uniform info;
            info.name = uniform.name;
            info.offset = uniform.offset;
            for (unsigned i = 0; i < uniform.type.rows; ++i)
            {
                const float value = uniform.initializer_value.as_float[i];
                if (!std::isfinite(value)) return unsupported("non-finite uniform initializer");
                info.defaults.push_back(value);
            }
            std::memcpy(compiled.uniform_defaults.data() + info.offset, info.defaults.data(), info.defaults.size() * sizeof(float));
            if (uniform.name == "Strength" && uniform.type.is_scalar())
            {
                compiled.strength_offset = info.offset;
                compiled.default_strength = info.defaults[0];
            }
            compiled.uniforms.push_back(std::move(info));
        }
        if (!options.reshade_mode && compiled.strength_offset == UINT32_MAX)
            return unsupported("legacy mode requires scalar float Strength");
        std::string assembly;
        if (!backend->assemble_code_for_entry_point(pass.vs_entry_point, compiled.vertex_glsl, assembly, error) ||
            !backend->assemble_code_for_entry_point(pass.ps_entry_point, compiled.fragment_glsl, assembly, error))
        { if (error.empty()) error = "GLSL entry-point generation failed"; return false; }
        compiled.technique = module.techniques[0].name;
        compiled.sampler = sampler.unique_name;
        compiled.linear_sampler = linear;
        compiled.dependencies = pp.included_files();
        output = std::move(compiled);
        return true;
    }
    catch (const std::exception& exception) { error = exception.what(); return false; }
}
