// SPDX-License-Identifier: BSD-3-Clause
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
namespace snowpastel::tracking
{
inline constexpr int avatars = 17, parts = 4, capacity = avatars * parts;
// Top-left normalized center/size. Metadata = distance, self, part, frame-local avatar slot.
// Part 0=face, 1=chest, 2=pelvis, 3=whole. Slots are not persistent avatar identities.
inline std::array<float, capacity * 4> regions {}, info {};
inline int count = 0;
inline int set(const float* bounds, const float* metadata, int size)
{
    regions = {}; info = {}; count = 0;
    if (size < 0 || size > capacity || (size && (!bounds || !metadata))) return -1;
    int last_slot = -1, last_part = -1, self_slot = -1;
    float last_distance = -1.f, last_self = 0.f;
    for (int i = 0; i < size; ++i)
    {
        const float* r = bounds + i * 4;
        const float* m = metadata + i * 4;
        for (int k = 0; k < 4; ++k)
            if (!std::isfinite(r[k]) || !std::isfinite(m[k])) return -1;
        if (r[2] <= 0 || r[3] <= 0 || m[0] < 0 || m[0] > 50 ||
            (m[1] != 0 && m[1] != 1) || m[2] < 0 || m[2] >= parts ||
            m[3] < 0 || m[3] >= avatars || m[2] != std::floor(m[2]) ||
            m[3] != std::floor(m[3])) return -1;
        const int part = int(m[2]), slot = int(m[3]);
        if (slot < last_slot || (slot == last_slot &&
            (part <= last_part || m[0] != last_distance || m[1] != last_self))) return -1;
        if (slot != last_slot && m[0] < last_distance) return -1;
        if (m[1] == 1) {
            if (self_slot >= 0 && self_slot != slot) return -1;
            self_slot = slot;
        }
        last_slot = slot; last_part = part; last_distance = m[0]; last_self = m[1];
    }
    if (size) {
        std::copy_n(bounds, size * 4, regions.begin());
        std::copy_n(metadata, size * 4, info.begin());
    }
    count = size;
    return 1;
}
}
