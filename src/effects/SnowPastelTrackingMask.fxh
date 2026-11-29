// Shared region geometry, inward feather and alpha-preserving compositing.
// SPDX-License-Identifier: LGPL-2.1-only
#ifndef SNOWPASTEL_TRACKING_MASK_FXH
#define SNOWPASTEL_TRACKING_MASK_FXH
uniform int RegionShape < ui_label = "範囲の形 / Shape"; ui_type = "combo";
    ui_items = "四角 / Rectangle\0楕円 / Ellipse\0角丸 / Rounded rectangle\0"; > = 0;
uniform float CornerRadius < ui_label = "角の丸み / Corner radius"; ui_type = "slider";
    ui_min = 0.0; ui_max = 0.5; ui_step = 0.01;
    ui_tooltip = "角丸のときに使用。短い辺に対する半径の割合 / Fraction of the shorter side, rounded rectangles only."; > = 0.2;
// Keep the old blur parameter name, so saved blur feather settings still load.
uniform float EdgeSoftness < ui_label = "範囲の境目 / Edge softness"; ui_type = "slider";
    ui_min = 0.0; ui_max = 0.5; ui_step = 0.01;
    ui_tooltip = "0でくっきり。値を増やすと範囲の内側へなじませる / Feather inward, relative to the shorter side."; > = 0.0;

// Positive inside. Units are fractions of the rectangle's shorter pixel side.
// Pixel-space proportions keep rounded corners circular at any aspect/resolution.
float SPShapeDistance(float2 uv, float4 region)
{
    float2 pixel_size = max(region.zw * ReShade::ScreenSize, 0.0001);
    float short_side = min(pixel_size.x, pixel_size.y);
    float2 half_size = pixel_size * 0.5 / short_side;
    float2 p = abs((uv-region.xy) * ReShade::ScreenSize / short_side);
    if (RegionShape == 1) {
        // Ellipse signed-distance approximation. Its zero set is the ellipse;
        // on the axes this gives the physical distance to the boundary exactly.
        float k0 = length(p / half_size);
        float k1 = length(p / (half_size * half_size));
        return k1 > 0.00001 ? k0 * (1.0-k0) / k1 : min(half_size.x, half_size.y);
    }
    float radius = RegionShape == 2 ? clamp(CornerRadius, 0.0, 0.5) : 0.0;
    float2 q = p - (half_size-radius);
    return radius - length(max(q, 0.0)) - min(max(q.x, q.y), 0.0);
}
float SPRegionCoverage(float2 uv, float4 region)
{
    float distance = SPShapeDistance(uv, region);
    if (distance < 0.0) return 0.0;
    return EdgeSoftness > 0.0 ? smoothstep(0.0, clamp(EdgeSoftness, 0.0, 0.5), distance) : 1.0;
}
bool SPIsBounds(float2 uv, float4 region)
{
    float distance_px = SPShapeDistance(uv, region) * min(region.z * BUFFER_WIDTH, region.w * BUFFER_HEIGHT);
    return ShowBounds && distance_px >= 0.0 && distance_px < 2.0;
}
float4 SPCompositeRegion(float4 original, float3 processed, float coverage)
{
    return float4(lerp(original.rgb, processed, saturate(coverage)), original.a);
}
#endif
