// SPDX-License-Identifier: MIT
// Sepia by CeeJay.dk, SweetFX commit 93ddf39b357f5da534ed6d34ba4ec8cc7dcfa361.
// SnowPastel adaptation: fixed Tint, COLOR shim, alpha wrapper, annotations and mip state.
// The upstream TintPass pixel function is unchanged. See ../LICENSE.
// UI annotations expanded below; no ReShadeUI.fxh dependency.

static const float3 Tint = float3(0.55, 0.43, 0.42); // Pinned upstream default.

uniform float Strength < ui_type = "slider";
	ui_min = 0.0; ui_max = 1.0;
	ui_tooltip = "Adjust the strength of the effect.";
> = 0.58;

#include "SnowPastelColorCompat.fxh"

float3 TintPass(float4 vois : SV_Position, float2 texcoord : TexCoord) : SV_Target
{
	float3 col = tex2D(ReShade::BackBuffer, texcoord).rgb;

	return lerp(col, col * Tint * 2.55, Strength);
}

// Viewer adapter preserves incoming alpha; upstream TintPass returns RGB only.
float4 SnowPastelSepiaPS(float4 position : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    return float4(TintPass(position, uv), tex2D(ReShade::BackBuffer, uv).a);
}

technique Tint
{
	pass
	{
		VertexShader = PostProcessVS;
		PixelShader = SnowPastelSepiaPS;
		GenerateMipMaps = false;
	}
}
