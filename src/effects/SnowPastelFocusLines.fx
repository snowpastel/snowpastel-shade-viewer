// Original manga-style focus lines for still photography.
#include "ReShade.fxh"
uniform float2 LineCenter < ui_label="Focus point"; ui_type="slider"; ui_min=0.0; ui_max=1.0; > = float2(0.50,0.46);
uniform float3 InkColor < ui_type="color"; > = float3(0.06,0.05,0.08);
uniform float ClearRadius < ui_label="Clear radius (frame height)"; ui_type="slider"; ui_min=0.08; ui_max=0.65; > = 0.30;
uniform float Strength < ui_type="slider"; ui_min=0.0; ui_max=1.0; > = 0.82;
float line_random(float index) { return frac(sin(index*127.1+311.7)*4371.535); }
float4 focus_lines(float4 pos:SV_Position,float2 uv:TEXCOORD):SV_Target {
    float4 source=tex2D(ReShade::BackBuffer,uv);
    float2 p=(uv-LineCenter)*float2(BUFFER_WIDTH*BUFFER_RCP_HEIGHT,1.0);
    float r=length(p);
    float angle=(atan2(p.y,p.x)/6.2831853+0.5)*180.0;
    float sector=floor(angle);
    float u=frac(angle);
    float tip=ClearRadius+line_random(sector)*0.19;
    float stroke=smoothstep(tip,tip+0.24,r);
    float width=stroke*(0.07+0.21*line_random(sector+42));
    float center=0.30+0.40*line_random(sector+87);
    float aa=min(0.18,180.0/(6.2831853*max(r,0.05)*BUFFER_HEIGHT));
    float coverage=(1.0-smoothstep(max(0.0,width-aa),width+aa,abs(u-center)))*stroke;
    return float4(lerp(source.rgb,InkColor,Strength*coverage),source.a);
}
technique FocusLines { pass { VertexShader=PostProcessVS; PixelShader=focus_lines; } }

