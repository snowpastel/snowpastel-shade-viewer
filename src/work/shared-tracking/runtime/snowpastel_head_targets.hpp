// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
namespace snowpastel::head_tracking
{
inline constexpr int capacity = 17; // Self plus nearest 16 other avatars.
inline std::array<float, capacity * 4> regions {}, info {};
inline int count = 0;
inline int set(const float* bounds, const float* metadata, int size)
{
    regions = {}; info = {}; count = 0;
    if (size < 0 || size > capacity || (size && (!bounds || !metadata))) return -1;
    for (int i = 0; i < size; ++i)
    {
        const float* r = bounds + i * 4;
        const float* m = metadata + i * 4;
        for (int k = 0; k < 4; ++k)
            if (!std::isfinite(r[k]) || !std::isfinite(m[k])) return -1;
        if (r[2] <= 0 || r[3] <= 0 || m[0] < 0 || m[0] > 50 ||
            (m[1] != 0 && m[1] != 1)) return -1;
    }
    if (size)
    {
        std::copy_n(bounds, size * 4, regions.begin());
        std::copy_n(metadata, size * 4, info.begin());
    }
    count = size;
    return 1;
}
}
