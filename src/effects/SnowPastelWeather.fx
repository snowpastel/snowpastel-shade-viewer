// Color and light treatments for existing weather in a photographed scene.
#include "ReShade.fxh"
uniform float Strength < ui_type="slider"; ui_min=0.0; ui_max=1.0; > = 0.85;
float luminance(float3 c){return dot(c,float3(0.2126,0.7152,0.0722));}
float4 grade(float4 c,float3 color){return float4(lerp(c.rgb,saturate(color),Strength),c.a);}
float4 sunrise(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float y=luminance(c.rgb);
    float3 sky=float3(0.10,0.055,-0.035)*4.0*y*(1.0-y);
    return grade(c,lerp(y,c.rgb,0.91)+sky+float3(0.028,0.027,0.034)*(1.0-y));
}
float4 sunset(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float y=luminance(c.rgb);
    float3 split=lerp(float3(0.035,-0.025,0.052),float3(0.17,0.047,-0.11),smoothstep(0.10,0.70,y));
    return grade(c,c.rgb+split*(1.0-smoothstep(0.78,1.0,y)));
}
float4 after_rain(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float y=luminance(c.rgb);
    float3 subdued=lerp(y,c.rgb,0.72);
    float3 air=float3(-0.032,0.025,0.055)*(1.0-y);
    return grade(c,subdued+air+0.035*smoothstep(0.65,0.9,y));
}
float4 gathering_storm(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float y=luminance(c.rgb);
    float3 gray=lerp(y,c.rgb,0.58);
    return grade(c,gray*(0.73+0.22*smoothstep(0.70,1.0,y))+float3(-0.014,0.023,0.014)*(1.0-y));
}
float4 midnight(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 c=tex2D(ReShade::BackBuffer,uv);
    float y=luminance(c.rgb);
    float lamps=smoothstep(0.32,0.78,y)*smoothstep(0.025,0.25,c.r-c.b);
    float3 night=lerp(y,c.rgb,0.74)*float3(0.68,0.74,0.87)+float3(0.008,0.016,0.039)*(1.0-y);
    return grade(c,lerp(night,c.rgb,lamps));
}
technique Sunrise {pass {VertexShader=PostProcessVS; PixelShader=sunrise;}}
technique Sunset {pass {VertexShader=PostProcessVS; PixelShader=sunset;}}
technique AfterRain {pass {VertexShader=PostProcessVS; PixelShader=after_rain;}}
technique GatheringStorm {pass {VertexShader=PostProcessVS; PixelShader=gathering_storm;}}
technique Midnight {pass {VertexShader=PostProcessVS; PixelShader=midnight;}}

