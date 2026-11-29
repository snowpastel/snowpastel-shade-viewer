// Shared location contract and selection helpers. No image-processing operation.
// SPDX-License-Identifier: LGPL-2.1-only
#ifndef SNOWPASTEL_TRACKING_FXH
#define SNOWPASTEL_TRACKING_FXH
#include "ReShade.fxh"
uniform float4 SPTrackingRegions[68] < source = "snowpastel_tracking_regions_v1"; >;
uniform float4 SPTrackingInfo[68] < source = "snowpastel_tracking_info_v1"; >;
uniform int SPTrackingCount < source = "snowpastel_tracking_count_v1"; > = 0;
uniform int TargetMode < ui_label = "対象 / Targets"; ui_type = "combo";
    ui_items = "自分だけ / Self only\0自分以外 / Others only\0全員 / Everyone\0"; > = 0;
// Whole body is exclusive; the other options choose at most three local parts.
uniform int PartMode < ui_label = "部位 / Body parts"; ui_type = "combo";
    ui_items = "顔 / Face\0胸 / Chest\0股間 / Pelvis\0全体 / Whole body\0顔と胸 / Face + chest\0顔と股間 / Face + pelvis\0胸と股間 / Chest + pelvis\0顔・胸・股間 / Three parts\0"; > = 0;
uniform float MaxDistance < ui_label = "対象の距離 (m) / Distance"; ui_type = "slider";
    ui_min = 1.0; ui_max = 50.0; ui_step = 1.0; > = 50.0;
uniform int MaxTargets < ui_label = "最大人数 / Maximum avatars"; ui_type = "slider";
    ui_min = 1; ui_max = 16; ui_step = 1; > = 16;
uniform float WidthScale < ui_label = "範囲の幅 / Width"; ui_type = "slider";
    ui_min = 0.5; ui_max = 2.0; ui_step = 0.05; > = 1.0;
uniform float HeightScale < ui_label = "範囲の高さ / Height"; ui_type = "slider";
    ui_min = 0.5; ui_max = 2.0; ui_step = 0.05; > = 1.0;
uniform float OffsetX < ui_label = "左右の補正 / Horizontal offset"; ui_type = "slider";
    ui_min = -1.0; ui_max = 1.0; ui_step = 0.01; > = 0.0;
uniform float OffsetY < ui_label = "上下の補正 / Vertical offset"; ui_type = "slider";
    ui_min = -1.0; ui_max = 1.0; ui_step = 0.01; > = 0.0;
uniform bool ShowBounds < ui_label = "範囲の確認枠 / Show bounds"; > = false;
#include "SnowPastelTrackingMask.fxh"

bool SPPartSelected(int part)
{
    if (PartMode <= 3) return part == PartMode;
    if (part == 3) return false;
    if (PartMode == 4) return part == 0 || part == 1;
    if (PartMode == 5) return part == 0 || part == 2;
    if (PartMode == 6) return part == 1 || part == 2;
    return PartMode == 7;
}

// Return an individual region and local 0..1 UV for image placement as well as
// masking. The nearest selected avatar/part wins overlaps. Slots are frame-local.
bool SPFindRegionMask(float2 uv, out float4 region, out float2 local_uv,
    out int part, out int slot, out float distance_m, out float coverage)
{
    region = 0; local_uv = 0; part = -1; slot = -1; distance_m = 0; coverage = 0;
    int selected = 0, previous_slot = -1;
    for (int i = 0; i < min(SPTrackingCount, 68); ++i)
    {
        float4 info = SPTrackingInfo[i];
        bool self = info.y > 0.5;
        if ((TargetMode == 0 && !self) || (TargetMode == 1 && self) ||
            info.x > clamp(MaxDistance, 1.0, 50.0) || !SPPartSelected(int(info.z))) continue;
        if (int(info.w) != previous_slot) {
            if (selected >= clamp(MaxTargets, 1, 16)) break;
            selected++; previous_slot = int(info.w);
        }
        float4 candidate = SPTrackingRegions[i];
        candidate.xy += candidate.zw * float2(OffsetX, OffsetY);
        candidate.zw *= max(float2(WidthScale, HeightScale), 0.01);
        if (any(abs(uv - candidate.xy) > candidate.zw * 0.5)) continue;
        float candidate_coverage = SPRegionCoverage(uv, candidate);
        // A nearer rectangle's cut-out corner must not hide a farther shape.
        if (candidate_coverage <= 0.0) continue;
        region = candidate;
        local_uv = (uv - region.xy) / region.zw + 0.5;
        part = int(info.z); slot = int(info.w); distance_m = info.x; coverage = candidate_coverage;
        return true;
    }
    return false;
}
bool SPFindRegionData(float2 uv, out float4 region, out float2 local_uv,
    out int part, out int slot, out float distance_m)
{
    float coverage;
    return SPFindRegionMask(uv, region, local_uv, part, slot, distance_m, coverage);
}
bool SPFindRegion(float2 uv, out float4 region, out float2 local_uv, out int part, out int slot)
{
    float distance_m;
    return SPFindRegionData(uv, region, local_uv, part, slot, distance_m);
}
#endif
