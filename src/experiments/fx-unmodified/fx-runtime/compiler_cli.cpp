// Diagnostic front end for the compiler linked into the unmodified-FX Viewer.
// SPDX-License-Identifier: LGPL-2.1-only
#include "compiler.h"
#include <fstream>
#include <iomanip>
#include <iostream>
int main(int argc, char** argv)
{
    if (argc != 3 && argc != 7)
    { std::cerr << "Usage: shadefxc input.fx output-prefix [--reshade include-dir width height]\n"; return 2; }
    snowpastel_fx::Options options;
    try
    {
        if (argc == 7)
        {
            if (std::string(argv[3]) != "--reshade") return 2;
            options.reshade_mode = true;
            options.include_path = std::filesystem::u8path(argv[4]);
            options.width = std::stoul(argv[5]); options.height = std::stoul(argv[6]);
        }
    }
    catch (const std::exception& e) { std::cerr << e.what(); return 2; }
    snowpastel_fx::Effect effect;
    std::string error;
    if (!snowpastel_fx::compile(std::filesystem::u8path(argv[1]), effect, error, options))
    { std::cerr << error << '\n'; return 1; }
    const std::string prefix = argv[2];
    std::ofstream(prefix + ".vert.glsl") << effect.vertex_glsl;
    std::ofstream(prefix + ".frag.glsl") << effect.fragment_glsl;
    std::ofstream out(prefix + ".json");
    out << "{\"uniform_size\":" << effect.uniform_size << ",\"strength_offset\":" << effect.strength_offset
        << ",\"default_strength\":" << effect.default_strength << ",\"linear_sampler\":" << (effect.linear_sampler ? "true" : "false")
        << ",\"uniform_defaults\":[";
    for (size_t i = 0; i < effect.uniform_defaults.size(); ++i) { if (i) out << ','; out << unsigned(effect.uniform_defaults[i]); }
    out << "],\"uniforms\":[";
    for (size_t i = 0; i < effect.uniforms.size(); ++i)
    {
        if (i) out << ',';
        const auto& u = effect.uniforms[i];
        out << "{\"name\":" << std::quoted(u.name) << ",\"offset\":" << u.offset << ",\"defaults\":[";
        for (size_t j = 0; j < u.defaults.size(); ++j) { if (j) out << ','; out << u.defaults[j]; }
        out << "]}";
    }
    out << "],\"dependencies\":[";
    for (size_t i = 0; i < effect.dependencies.size(); ++i)
    { if (i) out << ','; out << std::quoted(effect.dependencies[i].u8string()); }
    out << "]}\n";
    std::cout << "Compiled " << effect.technique << "; UBO=" << effect.uniform_size << "; uniforms=" << effect.uniforms.size() << '\n';
}
