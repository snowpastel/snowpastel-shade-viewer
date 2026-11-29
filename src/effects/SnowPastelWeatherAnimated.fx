#include "ReShade.fxh"

uniform float WeatherTime < source = "timer"; >;
uniform float Strength < ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; > = 0.9;
sampler WeatherScene { Texture = ReShade::BackBufferTex; MinFilter = LINEAR; MagFilter = LINEAR; AddressU = CLAMP; AddressV = CLAMP; };

float weather_hash(float2 cell)
{
    float3 p = frac(cell.xyx * float3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yzx + 33.33);
    return frac((p.x + p.y) * p.z);
}

float weather_noise(float2 p)
{
    float2 i = floor(p), f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(weather_hash(i), weather_hash(i + float2(1, 0)), f.x),
                lerp(weather_hash(i + float2(0, 1)), weather_hash(i + 1.0), f.x), f.y);
}

float2 weather_plane(float2 uv)
{
    return uv * float2(BUFFER_WIDTH * BUFFER_RCP_HEIGHT, 1.0);
}

// Needles grow off six axes. Stagger neighboring rosettes and vary their orientation.
float ice_needles(float2 p)
{
    float row = floor(p.y);
    p.x += 0.52 * row;
    float2 cell = floor(p);
    float seed = weather_hash(cell);
    float2 q = frac(p) - (0.42 + 0.16 * float2(seed, weather_hash(cell + 8.0)));
    float r = length(q);
    float angle = abs(frac((atan2(q.y, q.x + 0.00001) + seed) * 0.95493 + 0.5) - 0.5) * 1.0472;
    float x = r * cos(angle), y = r * sin(angle);
    float spine = 1.0 - smoothstep(0.003, 0.016, y);
    float side = abs(frac((x - 0.7 * y) * 9.0 + seed) - 0.5) / 9.0;
    float twigs = (1.0 - smoothstep(0.003, 0.013, side)) * (1.0 - smoothstep(0.01, 0.14 * (1.0 - x), y));
    return max(spine, twigs) * (1.0 - smoothstep(0.24, 0.42, r));
}

float4 weather_frost(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float4 scene = tex2D(ReShade::BackBuffer, uv);
    float2 p = weather_plane(uv);
    float2 border = weather_plane(min(uv, 1.0 - uv));
    float edge = min(border.x, border.y);
    float phase = frac(WeatherTime * 0.001 / 27.0);
    float growth = smoothstep(0.0, 0.62, phase) * (1.0 - smoothstep(0.74, 1.0, phase));
    float grain = weather_noise(p * 48.0);
    float reach = (0.025 + 0.185 * growth) * (0.48 + 0.84 * weather_noise(p * 8.0));
    float frozen = 1.0 - smoothstep(reach - 0.025, reach + 0.015, edge + (grain - 0.5) * 0.024);
    float crystals = ice_needles(p * 10.5) + 0.45 * ice_needles(p * 22.0 + 4.1);
    float alpha = Strength * frozen * saturate(0.17 + grain * 0.33 + crystals * 0.66);
    return float4(lerp(scene.rgb, float3(0.83, 0.93, 0.99), alpha), scene.a);
}

// Each cell has its own arrival, rest, slide and evaporation times.
void rain_layer(float2 p, float t, float scale, float seed, inout float2 bend, inout float shine)
{
    float2 g = p * float2(scale, scale * 0.52) + seed;
    g.y += weather_hash(float2(floor(g.x), seed)) * 3.8;
    float2 cell = floor(g);
    float h = weather_hash(cell + seed);
    float phase = frac(t * (0.10 + 0.075 * h) + weather_hash(cell + 11.0));
    float slide = smoothstep(0.31, 0.62, phase) * 0.56 + smoothstep(0.67, 0.86, phase) * 0.44;
    float head = 0.13 + 0.73 * slide;
    float2 q = frac(g);
    float track = 0.27 + 0.45 * h + 0.036 * sin(q.y * 8.0 + 17.0 * h);
    float presence = smoothstep(0.0, 0.12, phase) * (1.0 - smoothstep(0.86, 1.0, phase));
    float radius = (0.059 + 0.051 * weather_hash(cell + 2.0)) * lerp(0.55, 1.0, presence);
    float2 lens = float2(q.x - track, (q.y - head) / 0.59) / radius;
    float rr = dot(lens, lens);
    float cap = (1.0 - smoothstep(0.70, 1.0, rr)) * presence;
    float wake = (1.0 - smoothstep(0.008, 0.026, abs(q.x - track))) *
                 smoothstep(0.13, 0.21, q.y) * smoothstep(0.0, 0.05, head - q.y) *
                 (1.0 - smoothstep(0.03, 0.31, head - q.y)) * presence;
    bend += cap * lens * (0.11 / scale) + float2((q.x - track) * wake / scale, 0.0);
    float glint = 1.0 - smoothstep(0.10, 0.42, length(lens - float2(-0.33, -0.40)));
    shine += cap * (0.32 * glint - 0.18 * smoothstep(0.38, 0.94, rr)) + 0.050 * wake;
}

float4 weather_rain(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float2 p = weather_plane(uv), bend = 0.0;
    float shine = 0.0, t = WeatherTime * 0.001;
    rain_layer(p, t, 6.7, 2.1, bend, shine);
    rain_layer(p, t, 11.5, 17.4, bend, shine);
    float2 shift = bend * float2(BUFFER_HEIGHT * BUFFER_RCP_WIDTH, 1.0) * Strength;
    float4 scene = tex2D(ReShade::BackBuffer, uv);
    float3 wet = tex2D(WeatherScene, uv + shift).rgb;
    return float4(saturate(wet + Strength * shine), scene.a);
}

float4 weather_heat(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float4 scene = tex2D(ReShade::BackBuffer, uv);
    float meters = ReShade::GetLinearizedDepth(uv) * RESHADE_DEPTH_LINEARIZATION_FAR_PLANE;
    float2 p = weather_plane(uv);
    float t = WeatherTime * 0.001;
    // Slow pockets of hot air carry narrower layers of refraction upwards.
    float air = weather_noise(p * float2(4.7, 2.1) + float2(-0.16, 0.23) * t);
    float bend = weather_noise(p * float2(8.4, 3.6) + float2(0.12, 0.54) * t);
    float2 flow = p * float2(6.3, 25.0) + float2(1.7 * bend, 1.9 * t + 2.4 * air);
    float layer = 2.0 * weather_noise(flow) - 1.0;
    float shimmer = 2.0 * weather_noise(flow * float2(1.8, 2.35) + float2(9.1, 0.72 * t)) - 1.0;
    float range = smoothstep(1.25, 4.2, meters);
    float amount = Strength * range * lerp(0.60, 1.0, smoothstep(0.10, 0.63, uv.y)) *
                   lerp(0.38, 1.0, smoothstep(0.22, 0.77, air));
    float2 shift = float2((0.78 * layer + 0.22 * shimmer) * BUFFER_HEIGHT * BUFFER_RCP_WIDTH,
                          0.65 * shimmer + 0.35 * layer) * float2(0.018, 0.010) * amount;
    // Keep refracted background samples on the far side of foreground silhouettes.
    float sampleMeters = ReShade::GetLinearizedDepth(saturate(uv + shift)) * RESHADE_DEPTH_LINEARIZATION_FAR_PLANE;
    shift *= smoothstep(1.25, 3.0, sampleMeters);
    return float4(tex2D(WeatherScene, uv + shift).rgb, scene.a);
}

technique WeatherFrost { pass { VertexShader = PostProcessVS; PixelShader = weather_frost; } }
technique WeatherRain { pass { VertexShader = PostProcessVS; PixelShader = weather_rain; } }
technique WeatherHeat { pass { VertexShader = PostProcessVS; PixelShader = weather_heat; } }

// The pattern is fixed to the pane. Only the freezing front and thickness advance.
float4 weather_freezing_glass(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float4 scene = tex2D(ReShade::BackBuffer, uv);
    float2 p = weather_plane(uv);
    float2 border = weather_plane(min(uv, 1.0 - uv));
    // Blend the two advancing edges near a corner.
    float edge = min(border.x, border.y) - 0.045 * exp(-22.0 * abs(border.x - border.y));
    float phase = frac(WeatherTime * 0.001 / 27.0);
    float growth = smoothstep(0.0, 0.62, phase) * (1.0 - smoothstep(0.74, 1.0, phase));
    float field = weather_noise(p * 6.0 + 7.6);
    float reach = (0.014 + 0.22 * growth) * (0.66 + 0.68 * field);
    if (edge > reach + 0.035 || Strength <= 0.0)
        return scene;

    // Stretched, bent ridges form an interconnected grain instead of isolated flakes.
    float angle = 0.30 + 2.7 * weather_noise(p * 3.2 + 2.5);
    float2 along = float2(cos(angle), sin(angle));
    float2 across = float2(-along.y, along.x);
    float2 warp = float2(weather_noise(p * 14.0), weather_noise(p * 12.0 + 15.0));
    float2 grainUV = p + (warp - 0.5) * 0.026;
    float2 q = float2(grainUV.x + 0.55 * grainUV.y, grainUV.y - 0.55 * grainUV.x) * float2(38.0, 155.0);
    float2 s = float2(grainUV.y + 0.75 * grainUV.x, grainUV.x - 0.75 * grainUV.y) * float2(32.0, 145.0);
    float grooves = lerp(weather_noise(q), weather_noise(s), smoothstep(0.25, 0.70, field));
    float ridges = 1.0 - smoothstep(0.018, 0.15, abs(grooves - 0.54));
    float grain = weather_noise(p * 185.0 + 18.4);
    float front = reach - edge + 0.018 * (ridges - 0.5) + 0.014 * (grain - 0.5);
    float coverage = smoothstep(-0.007, 0.012, front);
    float thickness = smoothstep(0.002, 0.080, front);
    float2 aspectFix = float2(BUFFER_HEIGHT * BUFFER_RCP_WIDTH, 1.0);
    float2 center = uv + aspectFix * (along * (grain - 0.5) + across * (ridges - 0.5)) *
                          (0.002 + 0.004 * thickness);
    float2 a = along * aspectFix * (0.0008 + 0.006 * thickness);
    float2 b = across * aspectFix * (0.0006 + 0.003 * thickness);
    float3 transmitted = 0.20 * tex2Dlod(WeatherScene, float4(center, 0, 0)).rgb;
    transmitted += 0.13 * (tex2Dlod(WeatherScene, float4(center + a, 0, 0)).rgb +
                           tex2Dlod(WeatherScene, float4(center - a, 0, 0)).rgb +
                           tex2Dlod(WeatherScene, float4(center + b, 0, 0)).rgb +
                           tex2Dlod(WeatherScene, float4(center - b, 0, 0)).rgb);
    transmitted += 0.07 * (tex2Dlod(WeatherScene, float4(center + a + b, 0, 0)).rgb +
                           tex2Dlod(WeatherScene, float4(center - a - b, 0, 0)).rgb +
                           tex2Dlod(WeatherScene, float4(center + a - b, 0, 0)).rgb +
                           tex2Dlod(WeatherScene, float4(center - a + b, 0, 0)).rgb);
    float scatter = 0.05 + thickness * (0.20 + 0.31 * field) + 0.10 * ridges + 0.08 * grain;
    float3 glass = lerp(transmitted, float3(0.84, 0.91, 0.94), scatter);
    return float4(lerp(scene.rgb, glass, coverage * Strength), scene.a);
}

technique WeatherFreezingGlass { pass { VertexShader = PostProcessVS; PixelShader = weather_freezing_glass; } }
