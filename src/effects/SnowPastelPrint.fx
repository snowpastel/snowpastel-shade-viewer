// Original screen-print and darkroom effects for SnowPastel Shade Viewer.
#include "ReShade.fxh"

uniform float PrintScale < ui_type = "slider"; ui_min = 0.5; ui_max = 3.0; ui_step = 0.1; > = 1.0;
uniform float PaperMix < ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; > = 1.0;
uniform bool BackgroundOnly < ui_label = "Apply beyond focus distance"; > = false;
uniform float BackgroundMeters < ui_label = "Background starts at (m)"; ui_type = "slider"; ui_min = 1.0; ui_max = 100.0; > = 8.0;
uniform float PixelWidth < ui_label = "Pixel width at 1080p"; ui_type = "slider"; ui_min = 2.0; ui_max = 36.0; > = 9.0;
uniform bool RoundDots < ui_label = "Round color dots"; > = false;
uniform bool MonochromeDots < ui_label = "Grayscale dots"; > = false;
uniform bool RectangleOnly < ui_label = "Apply inside rectangle"; > = false;
uniform float2 RegionCenter < ui_label = "Rectangle center"; ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; > = float2(0.5,0.45);
uniform float2 RegionSize < ui_label = "Rectangle width and height"; ui_type = "slider"; ui_min = 0.01; ui_max = 1.0; > = float2(0.30,0.35);
uniform float BlurRadius < ui_label = "Blur radius at 1080p"; ui_type = "slider"; ui_min = 1.0; ui_max = 24.0; > = 9.0;

float3 ink_sample(float2 uv) { return tex2D(ReShade::BackBuffer, saturate(uv)).rgb; }
float ink_light(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
float2 ink_gradient(float2 uv) {
    float2 d = ReShade::PixelSize * PrintScale;
    return float2(ink_light(ink_sample(uv + float2(d.x, 0))) - ink_light(ink_sample(uv - float2(d.x, 0))),
                  ink_light(ink_sample(uv + float2(0, d.y))) - ink_light(ink_sample(uv - float2(0, d.y))));
}
float4 ink_finish(float2 uv, float3 result) {
    float4 original = tex2D(ReShade::BackBuffer, uv);
    float meters = ReShade::GetLinearizedDepth(uv) * RESHADE_DEPTH_LINEARIZATION_FAR_PLANE;
    float mask = BackgroundOnly ? smoothstep(BackgroundMeters, BackgroundMeters + 0.75, meters) : 1.0;
    if (RectangleOnly && any(abs(uv - RegionCenter) > RegionSize * 0.5)) mask = 0.0;
    return float4(lerp(original.rgb, saturate(result), PaperMix * mask), original.a);
}
float4 woodcut_ps(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target {
    float y = ink_light(ink_sample(uv));
    float stroke = abs(frac((pos.x + 1.7 * pos.y) / (9.0 * PrintScale)) - 0.5);
    float mark = smoothstep(0.30, 0.36, y + 0.30 * stroke - 1.3 * length(ink_gradient(uv)));
    float3 paper = lerp(float3(0.78,0.32,0.18), float3(0.98,0.89,0.69), smoothstep(0.42,0.62,y));
    return ink_finish(uv, lerp(float3(0.09,0.12,0.15), paper, mark));
}
float4 dots_ps(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target {
    float spacing = 7.0 * PrintScale;
    float2 grid = float2(0.866*pos.x + 0.5*pos.y, -0.5*pos.x + 0.866*pos.y) / spacing;
    float distance_to_center = length(frac(grid) - 0.5);
    float brightness = ink_light(ink_sample(uv));
    float radius = 0.70 * sqrt(saturate(1.0-brightness));
    float cover = 1.0-smoothstep(radius-0.05,radius+0.05,distance_to_center);
    return ink_finish(uv, lerp(float3(0.99,0.94,0.81), float3(0.08,0.17,0.30),cover));
}
float4 copper_ps(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target {
    float relief = dot(ink_gradient(uv), float2(-0.75,0.66));
    float shade = saturate(0.47 + 4.0*relief);
    float3 metal = lerp(float3(0.19,0.08,0.055),float3(0.91,0.65,0.40),shade);
    metal += smoothstep(0.57,0.85,shade)*float3(0.12,0.19,0.24);
    return ink_finish(uv,metal);
}
float4 solar_ps(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target {
    float3 c=ink_sample(uv);
    float3 threshold=float3(0.48,0.60,0.73);
    float3 dark=c/threshold;
    float3 light=(1.0-c)/(1.0-threshold);
    return ink_finish(uv,lerp(dark,light,smoothstep(threshold-0.03,threshold+0.03,c)));
}
technique Woodcut { pass { VertexShader = PostProcessVS; PixelShader = woodcut_ps; } }
technique Newsprint { pass { VertexShader = PostProcessVS; PixelShader = dots_ps; } }
technique CopperRelief { pass { VertexShader = PostProcessVS; PixelShader = copper_ps; } }
technique ColorSolarization { pass { VertexShader = PostProcessVS; PixelShader = solar_ps; } }
float3 tile_sample(float2 uv) {
    float cell = max(2.0, round(PixelWidth * BUFFER_HEIGHT / 1080.0));
    float2 grid_uv = saturate((floor(uv * ReShade::ScreenSize / cell) + 0.5) * cell * ReShade::PixelSize);
    // A foreground pixel at the center of a distant tile would bleed into the background.
    if (BackgroundOnly && ReShade::GetLinearizedDepth(grid_uv) * RESHADE_DEPTH_LINEARIZATION_FAR_PLANE <= BackgroundMeters)
        grid_uv = uv;
    return ink_sample(grid_uv);
}
float4 pixel_ps(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target {
    float3 sampled = tile_sample(uv);
    float3 palette = round(sampled * float3(7.0, 7.0, 5.0)) / float3(7.0, 7.0, 5.0);
    if (MonochromeDots) palette = round(ink_light(sampled) * 7.0) / 7.0;
    if (RoundDots) {
        float cell = max(2.0, round(PixelWidth * BUFFER_HEIGHT / 1080.0));
        float radius = length(frac(uv * ReShade::ScreenSize / cell) - 0.5) * cell;
        float ink = 1.0 - smoothstep(0.44 * cell - 0.5, 0.44 * cell + 0.5, radius);
        float3 ground = MonochromeDots ? float3(0.07, 0.07, 0.07) : float3(0.065, 0.073, 0.09);
        palette = lerp(ground, palette, ink);
    }
    return ink_finish(uv, palette);
}
technique PixelArt { pass { VertexShader = PostProcessVS; PixelShader = pixel_ps; } }
float4 mosaic_ps(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target {
    return ink_finish(uv,tile_sample(uv));
}
float4 soft_ps(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target {
    float3 total = 0.0; float weight_sum = 0.0;
    float2 step_uv = ReShade::PixelSize * (0.5 * BlurRadius * BUFFER_HEIGHT / 1080.0);
    [unroll] for (int y=-2; y<=2; y++) {
        [unroll] for (int x=-2; x<=2; x++) {
            float2 here=saturate(uv+float2(x,y)*step_uv);
            float weight=exp(-0.5 * float(x*x+y*y));
            if (BackgroundOnly && ReShade::GetLinearizedDepth(here)*RESHADE_DEPTH_LINEARIZATION_FAR_PLANE <= BackgroundMeters)
                weight=0.0;
            total+=weight*ink_sample(here); weight_sum+=weight;
        }
    }
    return ink_finish(uv,total/max(0.0001,weight_sum));
}
technique Mosaic { pass { VertexShader = PostProcessVS; PixelShader = mosaic_ps; } }
technique SoftFocus { pass { VertexShader = PostProcessVS; PixelShader = soft_ps; } }
uniform float LensStrength < ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; > = 0.70;
uniform float LensEdgeDark < ui_label = "Shade the edge of the lens"; ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; > = 0.0;
float4 lens_ps(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target {
    float2 offset = uv - 0.5;
    float aspect = BUFFER_WIDTH * BUFFER_RCP_HEIGHT;
    float2 circular = offset * float2(aspect, 1.0);
    float radius = length(circular) / sqrt(0.25 * (aspect * aspect + 1.0));
    // The inner 36% of the corner radius maps one-to-one, including facial proportions.
    float factor = 1.0 - 0.30 * LensStrength * smoothstep(0.36,1.0,radius);
    float edge = 1.0 - LensEdgeDark * smoothstep(0.62,0.99,radius);
    return ink_finish(uv, ink_sample(0.5 + offset * factor) * edge);
}
technique FisheyeLens { pass { VertexShader = PostProcessVS; PixelShader = lens_ps; } }
