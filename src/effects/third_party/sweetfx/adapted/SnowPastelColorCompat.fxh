// SnowPastel COLOR-only compatibility shim. SPDX-License-Identifier: MIT
// No ReShade.fxh implementation or depth/texture assets are included.
namespace ReShade
{
    texture2D BackBufferTex : COLOR;
    sampler2D BackBuffer
    {
        Texture = BackBufferTex;
        MinFilter = POINT;
        MagFilter = POINT;
        MipFilter = POINT;
        AddressU = CLAMP;
        AddressV = CLAMP;
        AddressW = CLAMP;
    };
}
// Runtime's world texture is OpenGL lower-left. Pixel function is unchanged.
void PostProcessVS(uint id : SV_VertexID, out float4 position : SV_Position, out float2 uv : TEXCOORD)
{
    uv = float2((id << 1) & 2, id & 2);
    position = float4(uv * 2.0 - 1.0, 0.0, 1.0);
}
