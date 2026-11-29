// Original game-state looks for posed screenshots. No timing or flashes.
#include "ReShade.fxh"
uniform float Strength < ui_type="slider"; ui_min=0.0; ui_max=1.0; > = 0.86;
float scene_luma(float3 c) {return dot(c,float3(0.2126,0.7152,0.0722));}
float edge_distance(float2 uv) {return length((uv-0.5)*2.0);}
float4 combine(float4 c,float3 result) {return float4(lerp(c.rgb,saturate(result),Strength),c.a);}
float4 low_health(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float w=smoothstep(0.25,1.3,edge_distance(uv));
    float3 red=c.rgb*float3(0.85,0.28,0.29)+float3(0.18,0.0,0.01);
    return combine(c,lerp(c.rgb,red,w));
}
float4 poison(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float y=scene_luma(c.rgb);
    float3 shadows=float3(0.13,0.005,0.20)*(1.0-smoothstep(0.12,0.55,y));
    float3 middle=float3(-0.10,0.16,-0.14)*4.0*y*(1.0-y);
    return combine(c,lerp(y,c.rgb,0.78)+shadows+middle);
}
float4 dizzy(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float2 p=uv-0.5;
    float2 tangent=float2(-p.y*BUFFER_HEIGHT*BUFFER_RCP_WIDTH,p.x*BUFFER_WIDTH*BUFFER_RCP_HEIGHT);
    float3 left=tex2D(ReShade::BackBuffer,saturate(uv+tangent*0.048+float2(0.005,0.002))).rgb;
    float3 right=tex2D(ReShade::BackBuffer,saturate(uv-tangent*0.035)).rgb;
    return combine(c,c.rgb*0.46+left*0.36+right*0.18);
}
float4 faint(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float r=edge_distance(uv);
    float tunnel=1.0-0.92*smoothstep(0.23,1.12,r);
    float3 faded=lerp(scene_luma(c.rgb),c.rgb,0.24);
    return combine(c,faded*tunnel);
}
technique LowHealth { pass { VertexShader=PostProcessVS; PixelShader=low_health; } }
technique Poison { pass { VertexShader=PostProcessVS; PixelShader=poison; } }
technique Dizziness { pass { VertexShader=PostProcessVS; PixelShader=dizzy; } }
technique Fainting { pass { VertexShader=PostProcessVS; PixelShader=faint; } }
uniform float ExposureLength < ui_label="Shake length at 1080p"; ui_type="slider"; ui_min=0.0; ui_max=50.0; > = 22.0;
uniform float AngleDegrees < ui_label="Direction (degrees)"; ui_type="slider"; ui_min=-180.0; ui_max=180.0; > = 28.0;
float4 hand_shake(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float a=AngleDegrees*0.01745329;
    float2 travel=float2(cos(a),sin(a))*ReShade::PixelSize*ExposureLength*BUFFER_HEIGHT/1080.0;
    float3 sum=0.0;
    for(int i=-8;i<=8;++i) sum+=tex2D(ReShade::BackBuffer,saturate(uv+travel*i/16.0)).rgb;
    return combine(c,sum/17.0);
}
technique HandShake { pass { VertexShader=PostProcessVS; PixelShader=hand_shake; } }

