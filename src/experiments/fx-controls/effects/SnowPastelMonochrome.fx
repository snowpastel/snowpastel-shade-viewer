// SnowPastel monochrome sample. SPDX-License-Identifier: MIT
#include "ReShade.fxh"
uniform float Strength < ui_min = 0.0; ui_max = 1.0; > = 1.0;
float3 MonochromePass(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float3 color = tex2D(ReShade::BackBuffer, uv).rgb;
    float gray = dot(color, float3(0.2126, 0.7152, 0.0722));
    return lerp(color, float3(gray, gray, gray), Strength);
}
technique SnowPastelMonochrome
{
    pass { VertexShader = PostProcessVS; PixelShader = MonochromePass; }
}
