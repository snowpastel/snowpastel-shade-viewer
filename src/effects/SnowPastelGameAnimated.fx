#include "ReShade.fxh"

uniform float ElapsedMs < source = "timer"; >;
uniform float Strength < ui_label = "Strength"; ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; > = 0.90;
uniform float PoisonPeriod < ui_label = "Poison cycle (seconds)"; ui_type = "slider"; ui_min = 2.0; ui_max = 32.0; > = 16.0;
uniform float HeartRate < ui_label = "Heart rate (BPM)"; ui_type = "slider"; ui_min = 40.0; ui_max = 140.0; > = 72.0;
uniform float ViewMotion < ui_label = "View movement"; ui_type = "slider"; ui_min = 0.0; ui_max = 1.0; > = 0.72;
uniform float DizzyPeriod < ui_label = "Dizzy sway (seconds)"; ui_type = "slider"; ui_min = 3.0; ui_max = 12.0; > = 6.5;

sampler SceneLinear { Texture = ReShade::BackBufferTex; MinFilter = LINEAR; MagFilter = LINEAR; };

float4 moved_scene(float2 uv, float2 shift)
{
    // Shift in units of screen height. Use the same zoom on both axes
    // and only as much as needed to keep the entire image inside its bounds.
    shift *= Strength * ViewMotion * float2(BUFFER_HEIGHT * BUFFER_RCP_WIDTH, 1.0);
    float zoomMargin = 2.0 * max(abs(shift.x), abs(shift.y));
    float3 rgb = tex2D(SceneLinear, (uv - 0.5) * (1.0 - zoomMargin) + 0.5 + shift).rgb;
    return float4(rgb, tex2D(ReShade::BackBuffer, uv).a);
}

float rim_distance(float2 p)
{
    float2 squared = p * p;
    return sqrt(sqrt(dot(squared, squared)));
}

float fog_hash(float2 cell)
{
    float3 h = frac(cell.xyx * float3(0.1031, 0.1030, 0.0973));
    h += dot(h, h.yzx + 33.33);
    return frac((h.x + h.y) * h.z);
}

float fog_noise(float2 p)
{
    float2 i = floor(p), f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(lerp(fog_hash(i), fog_hash(i + float2(1, 0)), f.x),
                lerp(fog_hash(i + float2(0, 1)), fog_hash(i + 1.0), f.x), f.y);
}

float4 poison_spread(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float cycles = ElapsedMs * 0.001 / max(PoisonPeriod, 0.1);
    float4 scene = tex2D(ReShade::BackBuffer, uv);
    float2 p = uv * 2.0 - 1.0;
    // Stagger the banks across the screen so the whole mist never inhales at once.
    float lag = dot(p, float2(0.23, -0.16)) + 0.10 * fog_noise(1.4 * p);
    float phase = frac(cycles + 0.10 * sin(2.1 * cycles) - lag);
    float spread = smoothstep(0.07, 0.46, phase) - smoothstep(0.55, 0.98, phase);
    float edge = rim_distance(p);
    float wind = cycles - 0.11 * sin(5.2 * cycles);
    float2 flow = p * float2(BUFFER_WIDTH * BUFFER_RCP_HEIGHT, 1.0) * (2.8 + 0.5 * spread)
                + float2(0.8, -1.4) * wind;
    float2 curl = float2(fog_noise(flow * 0.74), fog_noise(flow * 0.81 + 7.8));
    float2 billow = flow + (curl - 0.5) * 2.9;
    float body = fog_noise(billow);
    float wisp = fog_noise(2.4 * billow + float2(-0.5, 0.8) * cycles);
    float detail = fog_noise(5.3 * billow - cycles * 0.45);
    float density = smoothstep(0.24, 0.80, 0.54 * body + 0.32 * wisp + 0.14 * detail);
    float reach = smoothstep(0.93 - spread * 0.59, 1.19 - spread * 0.35, edge + 0.17 * (body - 0.5));
    float3 mist = lerp(float3(0.26, 0.10, 0.34), float3(0.45, 0.64, 0.25),
                       smoothstep(0.26, 0.75, wisp * 0.7 + curl.x * 0.3));
    return float4(lerp(scene.rgb, mist, Strength * reach * density * 0.86), scene.a);
}

float4 wind_fog_scene(float2 uv, bool lowHaze)
{
    float t = ElapsedMs * 0.001 / max(PoisonPeriod, 0.1);
    float4 scene = tex2D(ReShade::BackBuffer, uv);
    float2 p = 2.0 * uv - 1.0;
    // Follow a parcel of air. The broad density field is stationary in these
    // coordinates, so its silhouette travels right even as the wind eases.
    float travel = 1.65 * t - 0.09 * sin(4.0 * t);
    float2 air = float2(p.x * BUFFER_WIDTH * BUFFER_RCP_HEIGHT - travel, p.y);
    float2 bankUV = air * float2(1.75, 3.10) + float2(4.1, 8.6);
    float mass = 0.72 * fog_noise(bankUV) + 0.28 * fog_noise(bankUV * 2.13 + 5.7);
    float bank = smoothstep(0.25, 0.71, mass);

    if (lowHaze)
    {
        float front = 0.18 + 0.21 * fog_noise(float2(air.x * 1.1, 3.7));
        float pool = smoothstep(front - 0.29, front + 0.38, p.y + 0.21 * (mass - 0.5));
        float side = smoothstep(0.56, 1.04, abs(p.x));
        float density = (0.12 + 0.66 * pool + 0.12 * side) * (0.58 + 0.42 * bank);
        float3 haze = float3(0.48, 0.75, 0.36) * (0.50 + 0.20 * mass);
        return float4(lerp(scene.rgb, haze, Strength * density), scene.a);
    }

    // Twist just the fine strands around local centres inside the moving bank.
    // A zero twist at cell boundaries keeps neighbouring eddies joined.
    float2 eddy = air * 3.4;
    float2 local = frac(eddy) - 0.5;
    float seed = fog_hash(floor(eddy));
    float twist = (1.0 - smoothstep(0.0, 0.5, length(local))) *
                  (2.1 * sin(3.9 * t + seed * 6.28) + 1.0);
    float cs = cos(twist), sn = sin(twist);
    float2 curled = eddy - local + float2(cs * local.x - sn * local.y, sn * local.x + cs * local.y);
    float2 strandUV = curled * float2(1.25, 3.2) + float2(0.18, -0.24) * t;
    float vein = abs(fog_noise(strandUV) + 0.23 * fog_noise(2.1 * strandUV) - 0.62);
    float wisps = 1.0 - smoothstep(0.015, 0.17, vein);
    float reach = smoothstep(0.34, 1.04, rim_distance(p));
    float opacity = Strength * reach * bank * (0.58 + 0.28 * wisps);
    float3 mist = lerp(float3(0.26, 0.10, 0.34), float3(0.45, 0.64, 0.25),
                       smoothstep(0.24, 0.78, 0.62 * mass + 0.38 * wisps));
    return float4(lerp(scene.rgb, mist, opacity), scene.a);
}

float4 poison_wind(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    return wind_fog_scene(uv, false);
}

float4 poison_low_haze(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    return wind_fog_scene(uv, true);
}

technique PoisonWind { pass { VertexShader = PostProcessVS; PixelShader = poison_wind; } }
technique PoisonLowHaze { pass { VertexShader = PostProcessVS; PixelShader = poison_low_haze; } }

// Hash integer beat indices so independently compiled techniques use the same timing.
float beat_variation(float index)
{
    uint h = uint(index) + 17u;
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return float((h ^ (h >> 16)) & 65535u) / 65535.0;
}

float4 heartbeat_scene(float2 uv, bool moveView, bool strongOnly)
{
    float beats = ElapsedMs * HeartRate / 60000.0;
    // Interpolate noise over several beats so the clock drifts without jumping.
    float driftTime = beats * 0.55;
    float drift = lerp(beat_variation(floor(driftTime)), beat_variation(floor(driftTime) + 1.0),
                       smoothstep(0.0, 1.0, frac(driftTime)));
    float clock = beats + 0.32 * drift;
    float phase = frac(clock);
    float beat = floor(clock);
    float force = 0.74 + 0.26 * beat_variation(beat + 11.0);
    float echoStart = 0.23 + 0.07 * beat_variation(beat + 31.0);
    float first = smoothstep(0.0, 0.055, phase) - smoothstep(0.055, 0.23, phase);
    float rebound = smoothstep(0.11, 0.19, phase) - smoothstep(0.19, 0.32, phase);
    float second = smoothstep(echoStart, echoStart + 0.06, phase)
                 - smoothstep(echoStart + 0.06, echoStart + 0.23, phase);
    // The tint swells once and recedes across the whole beat. Keep the sharper
    // double impulse for motion only, so the red does not blink between taps.
    float swell = smoothstep(0.0, 0.24, phase) - smoothstep(0.24, 1.0, phase);
    float kick = force * (first - 0.27 * rebound + 0.19 * second);
    if (!moveView || (strongOnly && force < 0.89))
        kick = 0.0;
    float4 scene = moved_scene(uv, 0.009 * kick * float2(0.28 * sin(beat * 2.4), -1.0));
    float rim = smoothstep(0.46, 1.10, rim_distance(uv * 2.0 - 1.0));
    float3 crimson = scene.rgb * float3(0.53, 0.15, 0.18) + float3(0.28, 0.005, 0.015);
    return float4(lerp(scene.rgb, crimson, Strength * rim * (0.58 + 0.38 * force * swell)), scene.a);
}

float4 heartbeat(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    return heartbeat_scene(uv, true, false);
}

float4 heartbeat_still(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    return heartbeat_scene(uv, false, false);
}

float4 heartbeat_strong(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    return heartbeat_scene(uv, true, true);
}

technique PoisonSpread { pass { VertexShader = PostProcessVS; PixelShader = poison_spread; } }
technique Heartbeat { pass { VertexShader = PostProcessVS; PixelShader = heartbeat; } }
technique HeartbeatStill { pass { VertexShader = PostProcessVS; PixelShader = heartbeat_still; } }
technique HeartbeatStrongOnly { pass { VertexShader = PostProcessVS; PixelShader = heartbeat_strong; } }

float4 dizzy_sway(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float t = ElapsedMs * 0.001 / max(DizzyPeriod, 0.1);
    // Advance a continuous phase. The brief acceleration blends in and out;
    // subtracting the ramp makes the phase correction meet at both ends.
    float ramp = frac(0.47 * t + 0.08 * sin(0.9 * t));
    float angle = 3.14 * (t + 0.24 * (smoothstep(0.36, 0.65, ramp) - ramp));
    float sway = 0.75 * sin(angle) + 0.25 * sin(0.63 * angle + 1.4);
    float echo = 0.78 + 0.22 * sin(0.81 * angle - 0.7);
    float motion = Strength * ViewMotion;
    float roll = 0.033 * sway * motion;
    float aspect = BUFFER_WIDTH * BUFFER_RCP_HEIGHT;
    float2 p = (uv - 0.5) * float2(aspect, 1.0);
    float2 rotated = float2(p.x * cos(roll) - p.y * sin(roll), p.x * sin(roll) + p.y * cos(roll));
    float2 drift = motion * float2(0.009 * sway, 0.006 * cos(0.87 * angle + 0.8));
    // The images stay separated even when the roll crosses level.
    float2 ghost = motion * echo * float2(0.018 * cos(0.72 * angle), 0.014 * sin(0.72 * angle));
    // A fixed margin prevents the framing from zooming in and out with the sway.
    float fit = 1.0 + sin(0.033 * motion) * max(aspect, 1.0 / aspect);
    float2 sampleUV = 0.5 + rotated / float2(aspect, 1.0) * ((1.0 - 0.054 * motion) / fit) + drift;
    float3 base = tex2D(SceneLinear, sampleUV).rgb;
    float3 delayed = tex2D(SceneLinear, sampleUV + ghost).rgb;
    return float4(lerp(base, delayed, 0.27 * echo), tex2D(ReShade::BackBuffer, uv).a);
}

technique DizzySway { pass { VertexShader = PostProcessVS; PixelShader = dizzy_sway; } }
