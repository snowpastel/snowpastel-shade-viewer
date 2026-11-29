// One consumer of the common location connection. Processing belongs here.
// SPDX-License-Identifier: LGPL-2.1-only
#include "SnowPastelTracking.fxh"
uniform float PixelWidth < ui_label = "ドットの大きさ・通常/近距離 (1080p) / Normal-near pixel width"; ui_type = "slider";
    ui_min = 4.0; ui_max = 48.0; ui_step = 1.0; > = 18.0;
#include "SnowPastelTrackingDistance.fxh"
uniform float FarPixelWidth < ui_label = "遠距離のドットの大きさ (1080p) / Far pixel width"; ui_type = "slider";
    ui_min = 4.0; ui_max = 48.0; ui_step = 1.0; > = 18.0;
float4 tracked_mosaic_ps(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float4 original = tex2D(ReShade::BackBuffer, uv);
    float4 region; float2 local_uv; int part, slot; float distance_m, coverage;
    if (!SPFindRegionMask(uv, region, local_uv, part, slot, distance_m, coverage)) return original;
    if (SPIsBounds(uv, region)) return float4(1.0, 0.85, 0.1, original.a);
    float pixel_width = lerp(PixelWidth, FarPixelWidth, SPDistanceFactor(distance_m));
    float cell = max(2.0, round(clamp(pixel_width, 4.0, 48.0) * BUFFER_HEIGHT / 1080.0));
    float2 sample_uv = (floor(uv * ReShade::ScreenSize / cell) + 0.5) * cell * ReShade::PixelSize;
    sample_uv = clamp(sample_uv, saturate(region.xy - region.zw * 0.5),
                               saturate(region.xy + region.zw * 0.5));
    return SPCompositeRegion(original, tex2D(ReShade::BackBuffer, sample_uv).rgb, coverage);
}
technique TrackedMosaic
{
    pass { VertexShader = PostProcessVS; PixelShader = tracked_mosaic_ps; }
}
