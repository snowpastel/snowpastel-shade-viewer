// Original photo grades for SnowPastel Shade Viewer. No external LUT.
#include "ReShade.fxh"
uniform float Strength < ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; > = 1.0;
float photo_y(float3 c) { return dot(c,float3(0.2126,0.7152,0.0722)); }
float4 photo_finish(float4 input, float3 color) {
    return float4(lerp(input.rgb,saturate(color),Strength),input.a);
}
float4 airy(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float3 lift=lerp(photo_y(c.rgb),c.rgb,0.82);
    return photo_finish(c,1.0-pow(saturate(1.0-lift),1.18)*float3(0.94,0.96,0.98));
}
float4 warm_film(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float y=photo_y(c.rgb);
    float3 soft=lerp(y,c.rgb,0.94);
    float3 split=lerp(float3(-0.015,0.002,0.023),float3(0.055,0.014,-0.044),smoothstep(0.08,0.86,y));
    return photo_finish(c,pow(saturate(soft),0.93)+split);
}
float4 matte(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float3 muted=lerp(photo_y(c.rgb),c.rgb,0.70);
    return photo_finish(c,float3(0.084,0.075,0.09)+muted*float3(0.87,0.86,0.84));
}
float4 cool_morning(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float y=photo_y(c.rgb);
    float weight=(1.0-smoothstep(0.35,0.87,y));
    float3 balanced=lerp(y,c.rgb,0.90);
    return photo_finish(c,balanced+weight*float3(-0.019,0.020,0.055)+float3(0.006,0.003,0.0));
}
technique Airy { pass { VertexShader=PostProcessVS; PixelShader=airy; } }
technique WarmFilm { pass { VertexShader=PostProcessVS; PixelShader=warm_film; } }
technique Matte { pass { VertexShader=PostProcessVS; PixelShader=matte; } }
technique CoolMorning { pass { VertexShader=PostProcessVS; PixelShader=cool_morning; } }
float4 toy_ps(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 input=tex2D(ReShade::BackBuffer,uv);
    float2 from_center=uv-0.5;
    float edge=smoothstep(0.18,0.71,length(from_center));
    float2 fringe=from_center * edge * 0.003;
    float3 c=float3(tex2D(ReShade::BackBuffer,saturate(uv+fringe)).r,input.g,
                    tex2D(ReShade::BackBuffer,saturate(uv-fringe)).b);
    c=lerp(photo_y(c),c,1.16);
    c=(c-0.48)*1.09+0.50;
    c*=lerp(float3(1.03,1.0,0.97),float3(0.68,0.74,0.77),edge);
    return photo_finish(input,c);
}
technique ToyCamera { pass { VertexShader=PostProcessVS; PixelShader=toy_ps; } }
