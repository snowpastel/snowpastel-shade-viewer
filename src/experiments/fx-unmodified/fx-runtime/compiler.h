// SnowPastel FX experiment. SPDX-License-Identifier: LGPL-2.1-only
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace snowpastel_fx
{
struct Options
{
    bool reshade_mode = false;
    uint32_t width = 1, height = 1;
    std::filesystem::path include_path;
    uint32_t color_bit_depth = 16;
};
struct Uniform
{
    std::string name;
    uint32_t offset = 0;
    std::vector<float> defaults;
};
struct Effect
{
    std::string vertex_glsl;
    std::string fragment_glsl;
    std::string technique;
    std::string sampler;
    uint32_t uniform_size = 0;
    uint32_t strength_offset = UINT32_MAX;
    float default_strength = 0.f;
    std::vector<unsigned char> uniform_defaults;
    std::vector<Uniform> uniforms;
    std::vector<std::filesystem::path> dependencies;
    bool linear_sampler = false;
};
// One active COLOR sampler and VS/PS pass; finite initialized float1..4
// uniforms. ReShade mode enables real includes/macros and OpenGL vertex Y flip.
bool compile(const std::filesystem::path& file, Effect& output, std::string& error, const Options& options = {});
}
