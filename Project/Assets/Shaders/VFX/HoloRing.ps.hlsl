//=============================================================================
// VFX/HoloRing.ps.hlsl
// Procedural 3D Ground Hologram Ring (Lock-On / Intro Summon / AoE Telegraph, SM 6.0)
//=============================================================================

cbuffer HoloRingCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_CenterRadius;
    float4   g_Color;
    float4   g_Params; // x: mode(0..2), y: timeSec, z: progress, w: glowIntensity
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float2 LocalPos   : TEXCOORD0;
};

static const float kTwoPi = 6.2831853f;

float RingMask(float r, float centerR, float halfW, float aa)
{
    return 1.0f - smoothstep(halfW - aa, halfW + aa, abs(r - centerR));
}

float ArcMask(float ang, float count, float fill, float aa)
{
    float sec = frac((ang / kTwoPi) * count);
    float d = abs(sec - 0.5f);
    return 1.0f - smoothstep(fill * 0.5f - aa, fill * 0.5f + aa, d);
}

float4 PSMain(VSOutput input) : SV_TARGET
{
    float2 p = input.LocalPos;
    float r = length(p);
    if (r > 1.0f) discard;

    int mode = (int)round(g_Params.x);
    float t = g_Params.y;
    float prog = saturate(g_Params.z);
    float glow = max(g_Params.w, 0.5f);
    float ang = atan2(p.y, p.x);

    float intensity = 0.0f;
    float3 tint = g_Color.rgb;

    if (mode == 0)
    {
        // Mode 0: Lock-On Tactical Target Ring (Screenshot 5: rotating glowing orange-red arcs + thin inner ring + 4 ticks!)
        float innerRing = RingMask(r, 0.58f, 0.022f, 0.010f) + exp(-abs(r - 0.58f) * 26.0f) * 0.42f;
        float outerArcs = RingMask(r, 0.84f, 0.055f, 0.012f) * ArcMask(ang + t * 1.15f, 4.0f, 0.58f, 0.035f);
        float outerGlow = exp(-abs(r - 0.84f) * 14.0f) * ArcMask(ang + t * 1.15f, 4.0f, 0.65f, 0.08f) * 0.55f;
        float ticks     = RingMask(r, 0.72f, 0.026f, 0.008f) * ArcMask(ang - t * 0.70f, 4.0f, 0.14f, 0.025f);
        float softFloor = exp(-abs(r - 0.72f) * 5.5f) * 0.22f;

        intensity = innerRing * 0.95f + outerArcs * 1.45f + outerGlow + ticks * 1.25f + softFloor;
        tint = lerp(g_Color.rgb, float3(1.0f, 0.94f, 0.85f), saturate(outerArcs * 0.65f + innerRing * 0.45f));
    }
    else if (mode == 1)
    {
        // Mode 1: Stand-Up Intro Hologram Summon Circle
        float inner = RingMask(r, 0.50f, 0.020f, 0.009f) + exp(-abs(r - 0.50f) * 20.0f) * 0.40f;
        float dial  = RingMask(r, 0.68f, 0.028f, 0.008f) * ArcMask(ang - t * 0.50f, 24.0f, 0.36f, 0.04f);
        float outer = RingMask(r, 0.88f, 0.030f, 0.010f) * ArcMask(ang + t * 0.85f, 6.0f, 0.55f, 0.035f);
        intensity = (inner + dial * 0.95f + outer * 1.20f) * (1.0f - smoothstep(0.92f, 1.0f, r));
        tint = lerp(g_Color.rgb, float3(0.88f, 0.98f, 1.0f), saturate(outer * 0.55f + inner * 0.45f));
    }
    else
    {
        // Mode 2: Enemy AoE Danger Telegraph Ring (expanding fill to outer border)
        float border = RingMask(r, 0.94f, 0.032f, 0.012f) + exp(-abs(r - 0.94f) * 18.0f) * 0.48f;
        float fillWave = smoothstep(prog + 0.04f, prog - 0.02f, r) * (0.20f + 0.35f * smoothstep(max(0.0f, prog - 0.14f), prog, r));
        float pulse = 0.75f + 0.25f * sin(t * 16.0f);
        intensity = (border * 1.35f + fillWave) * pulse;
    }

    float alpha = saturate(intensity * g_Color.a);
    if (alpha <= 0.005f) discard;
    return float4(tint * (intensity * glow), alpha);
}
