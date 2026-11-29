// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include "snowpastel_tracking_targets.hpp"
#include "reshade_api.hpp"
#include <cstring>
namespace snowpastel::tracking
{
// Bind by the public source contract, never by an FX filename or uniform name.
// Enumerate after loading on each render: handles cannot outlive a reload or a
// capture runtime. Ordinary FX uniforms and unknown annotations remain untouched.
inline void publish(reshade::api::effect_runtime* runtime)
{
    namespace api = reshade::api;
    runtime->enumerate_uniform_variables(nullptr, [](api::effect_runtime* rt,
        api::effect_uniform_variable v, void*) {
        char source[96] = {};
        if (!rt->get_annotation_string_from_uniform_variable(v, "source", source)) return;
        const bool bounds = std::strcmp(source, "snowpastel_tracking_regions_v1") == 0;
        const bool metadata = std::strcmp(source, "snowpastel_tracking_info_v1") == 0;
        const bool length = std::strcmp(source, "snowpastel_tracking_count_v1") == 0;
        if (!bounds && !metadata && !length) return;
        api::format type; uint32_t rows, columns, array;
        rt->get_uniform_variable_type(v, &type, &rows, &columns, &array);
        if (length) {
            if (type == api::format::r32_sint && rows == 1 && columns == 1 && array == 0)
                rt->set_uniform_value_int(v, &count, 1, 0);
        } else if (type == api::format::r32_float && rows == 4 && columns == 1 && array == capacity) {
            rt->set_uniform_value_float(v, bounds ? regions.data() : info.data(), capacity * 4, 0);
        }
    }, nullptr);
}
}
