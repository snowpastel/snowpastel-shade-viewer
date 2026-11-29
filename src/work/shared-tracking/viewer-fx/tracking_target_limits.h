// SPDX-License-Identifier: LGPL-2.1-only
#pragma once
#include <algorithm>
#include <vector>
namespace SnowPastelTracking
{
// Transport limits only. Retain self data even when 16 other people are nearer,
// so an FX can independently choose self-only using the very same data packet.
template<class Target> void limitLocations(std::vector<Target>& targets)
{
    std::sort(targets.begin(), targets.end(), [](const auto& a, const auto& b) {
        return a.distance != b.distance ? a.distance < b.distance : a.id < b.id;
    });
    int others = 0;
    bool kept_self = false;
    targets.erase(std::remove_if(targets.begin(), targets.end(), [&](const auto& t) {
        if (!t.self) return others++ >= 16;
        if (kept_self) return true;
        kept_self = true;
        return false;
    }), targets.end());
}
}
