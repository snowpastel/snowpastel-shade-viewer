// Individual image placement using each tracked region's local UV.
// SPDX-License-Identifier: LGPL-2.1-only
#include "SnowPastelTracking.fxh"
uniform int ImageChoice < ui_label = "重ねる画像 / Image"; ui_type = "combo";
    ui_items = "サンプルマーク / Sample badge\0自分のPNG / Custom PNG\0";
    ui_tooltip = "Custom: replace SnowPastelTrackingCustom.png in the textures folder, then Reload. PNG alpha is supported."; > = 0;
uniform float ImageOpacity < ui_label = "画像の不透明度・通常/近距離 / Normal-near opacity"; ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.01; > = 1.0;
#include "SnowPastelTrackingDistance.fxh"
uniform float FarImageOpacity < ui_label = "遠距離の画像の不透明度 / Far opacity"; ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.01; > = 1.0;
uniform int ImageFit < ui_label = "画像の収め方 / Fit"; ui_type = "combo";
    ui_items = "全体を収める / Contain\0範囲を埋める / Cover\0範囲に伸ばす / Stretch\0"; > = 0;
uniform float ImageAspect < ui_label = "自分の画像の横÷縦 / Custom aspect"; ui_type = "slider";
    ui_min = 0.1; ui_max = 10.0; ui_step = 0.01;
    ui_tooltip = "Custom PNG width divided by height: square=1, 2:1=2. Sample badge is always square."; > = 1.0;
texture SPTrackingBadge < source = "SnowPastelTrackingBadge.png"; > { Width = 512; Height = 512; Format = RGBA8; };
texture SPTrackingCustom < source = "SnowPastelTrackingCustom.png"; > { Width = 512; Height = 512; Format = RGBA8; };
sampler SPTrackingBadgeSampler { Texture = SPTrackingBadge; };
sampler SPTrackingCustomSampler { Texture = SPTrackingCustom; };

float4 sp_tracked_overlay(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float4 original = tex2D(ReShade::BackBuffer, uv), region;
    float2 local_uv; int part, slot; float distance_m, coverage;
    if (!SPFindRegionMask(uv, region, local_uv, part, slot, distance_m, coverage)) return original;
    if (SPIsBounds(uv, region)) return float4(1.0, 0.85, 0.1, original.a);
    float region_aspect = max(region.z * BUFFER_WIDTH / (region.w * BUFFER_HEIGHT), 0.001);
    float image_aspect = ImageChoice == 0 ? 1.0 : clamp(ImageAspect, 0.1, 10.0);
    float2 image_uv = local_uv;
    if (ImageFit == 0) {
        if (region_aspect > image_aspect) image_uv.x = (local_uv.x-0.5)*region_aspect/image_aspect+0.5;
        else image_uv.y = (local_uv.y-0.5)*image_aspect/region_aspect+0.5;
    } else if (ImageFit == 1) {
        if (region_aspect > image_aspect) image_uv.y = (local_uv.y-0.5)*image_aspect/region_aspect+0.5;
        else image_uv.x = (local_uv.x-0.5)*region_aspect/image_aspect+0.5;
    }
    if (any(image_uv < 0.0) || any(image_uv > 1.0)) return original;
    float4 sticker = ImageChoice == 0 ? tex2D(SPTrackingBadgeSampler, image_uv) : tex2D(SPTrackingCustomSampler, image_uv);
    float opacity = lerp(ImageOpacity, FarImageOpacity, SPDistanceFactor(distance_m));
    return SPCompositeRegion(original, sticker.rgb, saturate(sticker.a * opacity) * coverage);
}
technique TrackedOverlay
{
    pass { VertexShader = PostProcessVS; PixelShader = sp_tracked_overlay; }
}
