// Original analog tape look. Deterministic scan lines keep still captures reproducible.
#include "ReShade.fxh"
uniform float TapeWear < ui_label="Tape wear"; ui_type="slider"; ui_min=0.0; ui_max=1.0; > = 0.7;
uniform float LowLightCast < ui_label="Fluorescent cast and shadow noise"; ui_type="slider"; ui_min=0.0; ui_max=1.0; > = 0.0;
float tape_hash(float2 p) {
    return frac(sin(dot(p,float2(12.9898,78.233)))*43758.5453);
}
float4 tape_ps(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 original=tex2D(ReShade::BackBuffer,uv);
    float line=floor(uv.y*360.0);
    float bottom=smoothstep(0.90,0.99,uv.y);
    float jitter=(tape_hash(float2(line,3))-0.5)*(0.0007+bottom*0.011);
    float2 p=saturate(uv+float2(jitter,0));
    float3 base=tex2D(ReShade::BackBuffer,p).rgb;
    float3 chroma=0.0;
    for(int i=0;i<6;++i) chroma+=tex2D(ReShade::BackBuffer,saturate(p-float2(i/650.0,0))).rgb/6.0;
    float3 weights=float3(0.299,0.587,0.114);
    float y=dot(base,weights);
    float noise=(tape_hash(floor(uv*float2(480,360)))-0.5)*(0.024+0.045*bottom);
    float3 tape=0.035+0.93*y+0.79*(chroma-dot(chroma,weights))+noise;
    float grain=tape_hash(floor(uv*float2(540,360))+float2(13,71))-0.5;
    tape+=LowLightCast*(float3(0.025,0.052,-0.052)*4.0*y*(1.0-y)
        +grain*(1.0-smoothstep(0.05,0.55,y))*0.10);
    return float4(lerp(original.rgb,saturate(tape),TapeWear),original.a);
}
technique AnalogTape { pass { VertexShader=PostProcessVS; PixelShader=tape_ps; } }
float4 television_ps(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float3 neighbor=tex2D(ReShade::BackBuffer,saturate(uv+float2(ReShade::PixelSize.x,0))).rgb;
    float scan=0.94+0.06*cos(uv.y*min(BUFFER_HEIGHT/3.0,260.0)*6.2831853);
    float phase=floor(pos.x)-3.0*floor(pos.x/3.0);
    float3 grille=1.0+0.035*cos((phase+float3(0,1,2))*2.0943951);
    float3 crt=lerp(c.rgb,neighbor,0.13)*scan*grille;
    return float4(lerp(c.rgb,saturate(crt),TapeWear),c.a);
}
technique RetroTV { pass { VertexShader=PostProcessVS; PixelShader=television_ps; } }

