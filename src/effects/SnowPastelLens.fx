// Highlight streaks from compact lights in the rendered world image.
#include "ReShade.fxh"
uniform float StreakGain < ui_type = "slider"; ui_min = 0.0; ui_max = 3.0; > = 1.2;
uniform float StreakLength < ui_type = "slider"; ui_min = 0.01; ui_max = 0.25; > = 0.11;
uniform float BrightThreshold < ui_type = "slider"; ui_min = 0.6; ui_max = 1.0; > = 0.83;

float streak_luma(float2 uv) { return dot(tex2D(ReShade::BackBuffer,saturate(uv)).rgb,float3(0.2126,0.7152,0.0722)); }
float4 streak_ps(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 input=tex2D(ReShade::BackBuffer,uv);
    float3 streak=0.0;
    [unroll] for(int i=-16;i<=16;++i) {
        float t=i/16.0;
        float2 here=uv+float2(StreakLength*t*abs(t),0.0);
        float3 c=tex2D(ReShade::BackBuffer,saturate(here)).rgb;
        float y=dot(c,float3(0.2126,0.7152,0.0722));
        float2 dy=float2(0.0,0.014);
        float shoulders=0.5*(streak_luma(here+dy)+streak_luma(here-dy));
        float hot=smoothstep(BrightThreshold,1.0,y)*smoothstep(0.02,0.19,y-shoulders);
        streak+=hot*c*exp(-2.4*abs(t));
    }
    float3 light=1.0-exp(-StreakGain*streak*float3(0.13,0.17,0.22));
    return float4(1.0-(1.0-input.rgb)*(1.0-light),input.a);
}
technique HighlightStreak { pass { VertexShader=PostProcessVS; PixelShader=streak_ps; } }

