// Optional per-consumer distance interpolation. No Viewer-side policy.
// SPDX-License-Identifier: LGPL-2.1-only
#ifndef SNOWPASTEL_TRACKING_DISTANCE_FXH
#define SNOWPASTEL_TRACKING_DISTANCE_FXH
uniform bool DistanceEnabled < ui_label = "距離で変える / Vary with distance";
    ui_tooltip = "オフは通常の値。オンは近距離と遠距離の値の間を変化 / Off uses the normal value; on interpolates near and far values."; > = false;
uniform float DistanceNear < ui_label = "近距離の基準 (m) / Near distance"; ui_type = "slider";
    ui_min = 0.0; ui_max = 50.0; ui_step = 0.5; > = 2.0;
uniform float DistanceFar < ui_label = "遠距離の基準 (m) / Far distance"; ui_type = "slider";
    ui_min = 0.0; ui_max = 50.0; ui_step = 0.5;
    ui_tooltip = "近距離以下なら近距離の位置で切り替え / If not greater than near distance, switch at near distance."; > = 20.0;
float SPDistanceFactor(float distance_m)
{
    if (!DistanceEnabled) return 0.0;
    float near_m = clamp(DistanceNear, 0.0, 50.0);
    float far_m = clamp(DistanceFar, near_m, 50.0);
    return far_m > near_m ? saturate((distance_m-near_m)/(far_m-near_m)) : step(near_m, distance_m);
}
#endif
