// Original SnowPastel sample. SPDX-License-Identifier: LGPL-2.1-only
// First adapter uses OpenGL lower-left UVs; no ReShade.fxh or external assets.
texture2D WorldColor : COLOR;
sampler2D WorldSampler
{
    Texture = WorldColor;
    MinFilter = POINT;
    MagFilter = POINT;
    MipFilter = POINT;
    AddressU = CLAMP;
    AddressV = CLAMP;
    AddressW = CLAMP;
};
uniform float Strength < ui_min = 0.0; ui_max = 1.0; > = 0.75;

void FullscreenVS(uint id : SV_VertexID, out float4 position : SV_Position, out float2 uv : TEXCOORD)
{
    uv = float2((id << 1) & 2, id & 2);
    position = float4(uv * 2.0 - 1.0, 0.0, 1.0);
}
float4 MonochromePS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float4 color = tex2D(WorldSampler, uv);
    float gray = dot(color.rgb, float3(0.2126, 0.7152, 0.0722));
    return float4(lerp(color.rgb, gray.xxx, saturate(Strength)), color.a);
}
technique SnowPastelMonochrome
{
    pass
    {
        VertexShader = FullscreenVS;
        PixelShader = MonochromePS;
        GenerateMipMaps = false;
    }
}
