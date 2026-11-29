// SPDX-License-Identifier: LGPL-2.1-only
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace SnowPastelTracking
{
struct Point { double x, y, z; };
struct Rect
{
    // Normalized world-image coordinates, origin at the bottom left. No UI scale.
    double left = 0, bottom = 0, right = 0, top = 0;
};

// Project a camera-facing rectangle in meters. The current scene matrix also
// accounts for camera zoom and capture resolution. Reject points crossing the
// near plane rather than drawing an enormous or mirrored rectangle.
inline bool project(const std::array<double, 16>& matrix, Point center,
                    Point right, Point up, double half_width, double half_height,
                    Rect& result, bool reject_offscreen = true)
{
    result = {};
    if (!std::isfinite(half_width) || !std::isfinite(half_height) ||
        half_width <= 0 || half_height <= 0) return false;
    Rect bounds { 1e30, 1e30, -1e30, -1e30 };
    for (int y : {-1, 1}) for (int x : {-1, 1})
    {
        const double p[4] = {center.x + x * half_width * right.x + y * half_height * up.x,
                             center.y + x * half_width * right.y + y * half_height * up.y,
                             center.z + x * half_width * right.z + y * half_height * up.z, 1};
        double clip[4] = {};
        for (int row = 0; row < 4; ++row)
            for (int col = 0; col < 4; ++col)
                clip[row] += matrix[col * 4 + row] * p[col];
        for (double value : clip) if (!std::isfinite(value)) return false;
        if (clip[3] <= 1e-6 || clip[2] < -clip[3] || clip[2] > clip[3]) return false;
        const double u = 0.5 * (clip[0] / clip[3] + 1);
        const double v = 0.5 * (clip[1] / clip[3] + 1);
        bounds.left = std::min(bounds.left, u); bounds.right = std::max(bounds.right, u);
        bounds.bottom = std::min(bounds.bottom, v); bounds.top = std::max(bounds.top, v);
    }
    if (reject_offscreen && (bounds.right <= 0 || bounds.left >= 1 || bounds.top <= 0 || bounds.bottom >= 1))
        return false;
    // Keep the real projected edges: offscreen sides must not stick to the border.
    result = bounds;
    return true;
}
}
