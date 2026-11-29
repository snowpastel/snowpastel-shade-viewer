#include "ReShade.fxh"

uniform float ElapsedMs < source = "timer"; >;
uniform float Strength < ui_type="slider"; ui_min=0.0; ui_max=1.0; > = 0.90;
uniform float PoisonPeriod < ui_label="Wind period (seconds)"; ui_type="slider"; ui_min=2.0; ui_max=32.0; > = 16.0;
uniform float CameraHeight < ui_label="Camera above ground (m)"; ui_type="slider"; ui_min=0.8; ui_max=12.0; > = 2.5;
uniform float Horizon < ui_label="Horizon (screen height)"; ui_type="slider"; ui_min=-0.5; ui_max=1.1; > = 0.50;

float ground_hash(float2 p)
{
    float3 h = frac(p.xyx * float3(0.1031, 0.1030, 0.0973));
    h += dot(h, h.yzx + 33.33);
    return frac((h.x + h.y) * h.z);
}

float ground_noise(float2 p)
{
    float2 i = floor(p), f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(ground_hash(i), ground_hash(i + float2(1, 0)), f.x),
                lerp(ground_hash(i + float2(0, 1)), ground_hash(i + 1.0), f.x), f.y);
}

float4 ground_fog(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float4 scene = tex2D(ReShade::BackBuffer, uv);
    float depth = ReShade::GetLinearizedDepth(uv);
    float slope = (uv.y - Horizon) * 1.10; // Approximate a level camera with a 58-degree vertical FOV.
    if (slope <= 0.0 || depth <= 0.0 || depth >= 0.9999)
        return scene;

    // Intersect the view ray with a shallow horizontal slab, stopping at the visible surface.
    const float thickness = 0.68;
    float startZ = (CameraHeight - thickness) / slope;
    float stopZ = min(min(CameraHeight / slope, depth * RESHADE_DEPTH_LINEARIZATION_FAR_PLANE), 46.0);
    if (stopZ <= startZ)
        return scene;

    float stepZ = (stopZ - startZ) / 6.0;
    float rayX = (uv.x - 0.5) * 1.10 * BUFFER_WIDTH * BUFFER_RCP_HEIGHT;
    float t = ElapsedMs * 0.001 / max(PoisonPeriod, 0.1);
    float wind = 3.6 * t - 0.12 * sin(4.0 * t);
    float column = 0.0;
    for (int i = 0; i < 6; ++i)
    {
        float z = startZ + (i + 0.5) * stepZ;
        float height = CameraHeight - slope * z;
        float2 parcel = float2(rayX * z - wind, z);
        float body = ground_noise(parcel * float2(0.32, 0.53));
        float fold = ground_noise(parcel * float2(0.68, 1.17) + float2(1.8, 0.15 * t) + body);
        float bank = smoothstep(0.25, 0.77, 0.73 * body + 0.27 * fold);
        float top = lerp(0.12, thickness, bank);
        column += bank * (1.0 - smoothstep(0.0, top, height)) * (1.0 - smoothstep(27.0, 46.0, z));
    }
    float amount = 1.0 - exp(-0.74 * stepZ * column);
    float3 haze = float3(0.48, 0.75, 0.36) * lerp(0.54, 0.70, amount);
    return float4(lerp(scene.rgb, haze, Strength * amount), scene.a);
}

technique PoisonGroundFog { pass { VertexShader=PostProcessVS; PixelShader=ground_fog; } }
