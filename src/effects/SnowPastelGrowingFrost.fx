#include "ReShade.fxh"

uniform float FrostDeltaMs < source = "frametime"; >;
uniform uint FrostFrame < source = "framecount"; >;
uniform int FrostDraw < source = "random"; min = 1; max = 32767; >;
uniform float Strength < ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; > = 0.9;

texture FrostArt < source = "SnowPastelFrostVeins.png"; > { Width = 1536; Height = 864; Format = RGBA8; };
sampler FrostMap { Texture = FrostArt; MinFilter = LINEAR; MagFilter = LINEAR; AddressU = CLAMP; AddressV = CLAMP; };
sampler ThroughGlass { Texture = ReShade::BackBufferTex; MinFilter = LINEAR; MagFilter = LINEAR; AddressU = CLAMP; AddressV = CLAMP; };

texture FrostHistory { Width = 1; Height = 1; Format = RGBA32F; };
texture FrostNext { Width = 1; Height = 1; Format = RGBA32F; };
sampler FrostPrevious { Texture = FrostHistory; };
sampler FrostCurrent { Texture = FrostNext; };

float4 advance_frost(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float4 last = tex2D(FrostPrevious, float2(0.5, 0.5));
    float frame = float(FrostFrame % 65536u);
    float stepFrames = frame - last.z;
    if (stepFrames < 0.0) stepFrames += 65536.0;
    if (last.w != 9137.0 || stepFrames > 1.0)
        return float4(0.0, float(FrostDraw) / 32768.0, frame, 9137.0);
    float seconds = min(96.0, last.x + stepFrames * min(0.5, max(0.0, FrostDeltaMs * 0.001)));
    return float4(seconds, last.y, frame, 9137.0);
}

float4 remember_frost(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    return tex2D(FrostCurrent, float2(0.5, 0.5));
}

// A fresh orientation and a smooth warp on each activation keep clusters rooted
// at the rim while changing where they start and how far they project inwards.
float2 frost_coordinates(float2 uv, float seed)
{
    float2 p = lerp(uv, 1.0 - uv, step(0.5, frac(seed * float2(17.0, 31.0))));
    float2 wave = sin(6.283185 * (p.yx * float2(1.3, 1.1) + seed * float2(7.0, 13.0)));
    return p + 0.065 * sin(3.141593 * p) * wave;
}

float4 growing_frost(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float4 scene = tex2D(ReShade::BackBuffer, uv);
    float2 state = tex2D(FrostCurrent, float2(0.5, 0.5)).xy;
    float2 pane = frost_coordinates(uv, state.y);
    float4 art = tex2D(FrostMap, pane);
    float localSpeed = 1.0 + 0.19 * sin(6.283185 * (state.y * 9.0 + pane.x + 0.7 * pane.y));
    float growth = state.x * localSpeed / 52.0;
    float veins = art.r * smoothstep(0.0, 0.017, growth - art.b);
    float age = growth - art.a;
    float film = smoothstep(0.0, 0.15, age);
    if (veins + film < 0.001 || Strength <= 0.0)
        return scene;

    float2 stepUV = float2(1.0 / 1536.0, 1.0 / 864.0);
    float2 relief = float2(tex2Dlod(FrostMap, float4(pane + float2(stepUV.x, 0), 0, 0)).r -
                           tex2Dlod(FrostMap, float4(pane - float2(stepUV.x, 0), 0, 0)).r,
                           tex2Dlod(FrostMap, float4(pane + float2(0, stepUV.y), 0, 0)).r -
                           tex2Dlod(FrostMap, float4(pane - float2(0, stepUV.y), 0, 0)).r);
    float2 aspect = float2(BUFFER_HEIGHT * BUFFER_RCP_WIDTH, 1.0);
    float2 center = uv + relief * aspect * (0.009 * veins + 0.004 * film);
    float2 blur = aspect * (0.001 + 0.005 * art.g) * film;
    float3 light = 0.32 * tex2Dlod(ThroughGlass, float4(center, 0, 0)).rgb;
    light += 0.17 * (tex2Dlod(ThroughGlass, float4(center + blur, 0, 0)).rgb +
                     tex2Dlod(ThroughGlass, float4(center - blur, 0, 0)).rgb +
                     tex2Dlod(ThroughGlass, float4(center + float2(blur.x, -blur.y), 0, 0)).rgb +
                     tex2Dlod(ThroughGlass, float4(center + float2(-blur.x, blur.y), 0, 0)).rgb);
    float scatter = (0.14 + 0.40 * art.g) * film + veins * (0.39 + 0.32 * saturate(relief.x - relief.y));
    // Old ice can become fully opaque in outlying patches; the center stays translucent.
    float2 border = min(uv, 1.0 - uv);
    float edge = min(border.x * BUFFER_WIDTH * BUFFER_RCP_HEIGHT, border.y);
    float bank = 1.0 - smoothstep(0.08, 0.36, edge + 0.19 * (art.a - 0.4) + 0.14 * (0.55 - art.g));
    float deposit = smoothstep(0.09, 0.73, age) * bank;
    float opacity = saturate(Strength * (scatter + 1.12 * deposit));
    float3 ice = float3(0.86, 0.92, 0.96) * (0.90 + 0.10 * art.g);
    return float4(lerp(lerp(scene.rgb, light, Strength), ice, opacity), scene.a);
}

technique WeatherGrowingFrost
{
    pass Advance { VertexShader = PostProcessVS; PixelShader = advance_frost; RenderTarget = FrostNext; }
    pass Store { VertexShader = PostProcessVS; PixelShader = remember_frost; RenderTarget = FrostHistory; }
    pass Glass { VertexShader = PostProcessVS; PixelShader = growing_frost; }
}
