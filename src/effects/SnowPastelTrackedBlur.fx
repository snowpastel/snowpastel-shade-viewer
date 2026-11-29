// Tracked Gaussian blur: a consumer of the shared location connection.
// SPDX-License-Identifier: LGPL-2.1-only
#include "SnowPastelTracking.fxh"
uniform float BlurRadius < ui_label = "ぼかし半径 (1080p) / Radius"; ui_type = "slider";
    ui_min = 1.0; ui_max = 48.0; ui_step = 1.0; > = 18.0;
uniform float BlurAmount < ui_label = "ぼかしの強さ・通常/近距離 / Normal-near strength"; ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.01; > = 1.0;
#include "SnowPastelTrackingDistance.fxh"
uniform float FarBlurAmount < ui_label = "遠距離のぼかしの強さ / Far strength"; ui_type = "slider";
    ui_min = 0.0; ui_max = 1.0; ui_step = 0.01; > = 1.0;
texture SPBlurHorizontal { Width = BUFFER_WIDTH; Height = BUFFER_HEIGHT; Format = RGBA8; };
sampler SPBlurHorizontalSampler { Texture = SPBlurHorizontal; };

float4 sp_blur_horizontal(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float3 sum = 0; float total = 0;
    float step_px = clamp(BlurRadius, 1.0, 48.0) * BUFFER_HEIGHT / 1080.0 / 6.0;
    [unroll] for (int i = -6; i <= 6; ++i) {
        float weight = exp(-float(i * i) / 18.0);
        sum += tex2D(ReShade::BackBuffer, uv + float2(i * step_px * ReShade::PixelSize.x, 0)).rgb * weight;
        total += weight;
    }
    return float4(sum / total, 1.0);
}
float4 sp_tracked_blur(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float4 original = tex2D(ReShade::BackBuffer, uv), region;
    float2 local_uv; int part, slot; float distance_m, coverage;
    if (!SPFindRegionMask(uv, region, local_uv, part, slot, distance_m, coverage)) return original;
    if (SPIsBounds(uv, region)) return float4(1.0, 0.85, 0.1, original.a);
    float3 sum = 0; float total = 0;
    float step_px = clamp(BlurRadius, 1.0, 48.0) * BUFFER_HEIGHT / 1080.0 / 6.0;
    [unroll] for (int i = -6; i <= 6; ++i) {
        float weight = exp(-float(i * i) / 18.0);
        sum += tex2D(SPBlurHorizontalSampler, uv + float2(0, i * step_px * ReShade::PixelSize.y)).rgb * weight;
        total += weight;
    }
    float amount = lerp(BlurAmount, FarBlurAmount, SPDistanceFactor(distance_m));
    return SPCompositeRegion(original, sum / total, saturate(amount) * coverage);
}
technique TrackedBlur
{
    pass Horizontal { VertexShader = PostProcessVS; PixelShader = sp_blur_horizontal; RenderTarget = SPBlurHorizontal; }
    pass Composite { VertexShader = PostProcessVS; PixelShader = sp_tracked_blur; }
}
