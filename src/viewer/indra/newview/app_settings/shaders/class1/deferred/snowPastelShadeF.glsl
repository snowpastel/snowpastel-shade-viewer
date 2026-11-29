// SnowPastel Shade Viewer experiment. SPDX-License-Identifier: LGPL-2.1-only
// Original implementation; no third-party FX or textures are included.
out vec4 frag_color;
uniform sampler2D diffuseRect;
uniform int shade_effect;
uniform float shade_amount;
uniform vec4 shade_capture_uv;
in vec2 vary_fragcoord;

void main()
{
    vec4 color = texture(diffuseRect, vary_fragcoord);
    if (shade_effect == 0)
    {
        // Display-referred RGB after upstream tone mapping/gamma correction.
        vec3 pastel = color.rgb * vec3(0.96, 0.90, 0.98) + vec3(0.04, 0.025, 0.035);
        color.rgb = mix(color.rgb, pastel, shade_amount);
    }
    else
    {
        vec2 uv = vary_fragcoord * shade_capture_uv.zw + shade_capture_uv.xy;
        vec2 p = (uv - 0.5) * 2.0;
        float edge = smoothstep(0.15, 1.25, dot(p, p));
        color.rgb *= 1.0 - shade_amount * edge;
    }
    // Preserve alpha; upstream final presentation still writes original depth/noise.
    frag_color = color;
}
