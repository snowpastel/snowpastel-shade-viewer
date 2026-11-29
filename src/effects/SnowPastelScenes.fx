// Original screen-space photography effects for SnowPastel Shade Viewer.
#include "ReShade.fxh"

uniform float Strength < ui_type="slider"; ui_min=0.0; ui_max=1.0; > = 0.9;
uniform float FocusHeight < ui_type="slider"; ui_min=0.0; ui_max=1.0; > = 0.52;
uniform float FocusWidth < ui_type="slider"; ui_min=0.02; ui_max=0.35; > = 0.10;
uniform float BlurRadius < ui_type="slider"; ui_min=1.0; ui_max=24.0; > = 12.0;

float luma(float3 c) { return dot(c,float3(0.2126,0.7152,0.0722)); }
float4 finish_photo(float4 c,float3 result) { return float4(lerp(c.rgb,saturate(result),Strength),c.a); }
float3 sample_rgb(float2 uv) { return tex2Dlod(ReShade::BackBuffer,float4(saturate(uv),0,0)).rgb; }

float4 miniature(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float blur=smoothstep(FocusWidth,FocusWidth+0.28,abs(uv.y-FocusHeight));
    float2 radius=blur*BlurRadius*BUFFER_HEIGHT/720.0*ReShade::PixelSize;
    float3 sum=c.rgb;
    for(int i=0;i<24;++i) {
        float angle=i*2.399963;
        float2 offset=float2(cos(angle),sin(angle))*sqrt((i+0.5)/24.0);
        sum+=sample_rgb(uv+radius*offset);
    }
    float3 rgb=sum/25.0;
    return finish_photo(c,(lerp(luma(rgb),rgb,1.16)-0.5)*1.04+0.5);
}
float4 portrait(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float3 total=c.rgb;
    float weights=1.0;
    float y=luma(c.rgb);
    for(int i=0;i<16;++i) {
        float angle=i*2.399963;
        float2 offset=float2(cos(angle),sin(angle))*sqrt((i+0.5)/16.0);
        float3 s=sample_rgb(uv+offset*4.5*BUFFER_HEIGHT/720.0*ReShade::PixelSize);
        float3 diff=s-c.rgb;
        float w=exp(-dot(diff,diff)*95.0);
        total+=s*w;
        weights+=w;
    }
    float warmth=c.r-c.b;
    float mask=smoothstep(-0.025,0.075,warmth)*(1.0-smoothstep(0.35,0.65,warmth))
        *smoothstep(-0.055,0.02,c.r-c.g)*smoothstep(0.03,0.17,y);
    float3 soft=lerp(c.rgb,total/weights,0.78);
    return finish_photo(c,lerp(c.rgb,soft+0.022*4.0*y*(1.0-y),mask));
}
float4 appetizing(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float y=luma(c.rgb);
    float mid=4.0*y*(1.0-y);
    float warmth=smoothstep(-0.03,0.22,c.r-c.b);
    float3 vivid=lerp(y,c.rgb,1.0+mid*(0.10+0.12*warmth));
    float neutral=1.0-smoothstep(0.78,0.98,y);
    return finish_photo(c,vivid+mid*neutral*(float3(0.018,0.013,0.005)+warmth*float3(0.026,0.008,-0.012)));
}
float bright_gate(float3 c) { return smoothstep(0.58,0.95,max(c.r,max(c.g,c.b))); }
float4 night_glow(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float3 glow=0.0;
    float2 step_size=ReShade::PixelSize*BUFFER_HEIGHT/720.0;
    for(int k=1;k<=9;++k) {
        float weight=(10.0-k)/90.0;
        for(int d=0;d<4;++d) {
            float2 direction=float2((d<2)?1.0:-1.0,(d==0||d==2)?0.55:-0.55);
            float3 spot=sample_rgb(uv+direction*step_size*k*1.8);
            glow+=spot*bright_gate(spot)*weight;
        }
    }
    float3 lifted=c.rgb+(1.0-c.rgb)*glow*float3(0.72,0.68,0.92);
    return finish_photo(c,lifted);
}
technique Miniature { pass { VertexShader=PostProcessVS; PixelShader=miniature; } }
technique SoftSkin { pass { VertexShader=PostProcessVS; PixelShader=portrait; } }
technique FoodPhoto { pass { VertexShader=PostProcessVS; PixelShader=appetizing; } }
technique NightLights { pass { VertexShader=PostProcessVS; PixelShader=night_glow; } }
