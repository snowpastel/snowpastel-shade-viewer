// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "runtime_internal.hpp"

namespace snowpastel
{
// ReShade.fxh declares DEPTH even for many color-only FX. Inspect the actual
// pass bindings so an unused declaration does not disable a working technique.
template<typename Bound>
inline std::string_view missing_input(const reshade::effect &effect,
    const reshade::technique &technique, size_t permutation, Bound bound)
{
    if (permutation >= effect.permutations.size() || permutation >= technique.permutations.size())
        return {};
    const auto &module = effect.permutations[permutation].module;
    for (const auto &pass : technique.permutations[permutation].passes)
        for (const auto &binding : pass.texture_bindings)
        {
            const auto &name = module.samplers.at(binding.index).texture_name;
            for (const auto &texture : module.textures)
                if (texture.unique_name == name && !texture.semantic.empty() && texture.semantic != "COLOR" && !bound(texture.semantic))
                    return texture.semantic;
        }
    return {};
}
}
