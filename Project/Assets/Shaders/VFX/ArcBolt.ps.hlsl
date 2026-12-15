//=============================================================================
// VFX/ArcBolt.ps.hlsl
// Procedural Jagged Electric Lightning Arc Pixel Shader (SM 6.0)
//=============================================================================

cbuffer ArcBoltCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_StartPos;
    float4   g_EndPos;    // w: seed
    float4   g_CameraPos; // w: timeSec
    float4   g_Color;
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float2 UV         : TEXCOORD0;
};

float Hash11(float n)
{
    return frac(sin(n * 127.1f + 311.7f) * 43758.5453f);
}

float Noise1D(float x)
{
    float i = floor(x);
    float f = frac(x);
    f = f * f * (3.0f - 2.0f * f);
    return lerp(Hash11(i), Hash11(i + 1.0f), f);
}

float4 PSMain(VSOutput input) : SV_TARGET
{
    float u = input.UV.x;
    float v = input.UV.y * 2.0f - 1.0f; // -1..+1

    float tStep = floor(g_CameraPos.w * 28.0f) * 3.17f + g_EndPos.w * 19.3f;
    float pinch = sin(u * 3.14159265f);

    // Multi-octave jagged electric displacement
    float disp1 = (Noise1D(u * 9.0f + tStep) - 0.5f) * 0.65f;
    float disp2 = (Noise1D(u * 23.0f - tStep * 1.7f) - 0.5f) * 0.28f;
    float disp3 = (Noise1D(u * 48.0f + tStep * 2.3f) - 0.5f) * 0.12f;
    float centerV = (disp1 + disp2 + disp3) * pinch;

    float dMain = abs(v - centerV);
    float core = exp(-dMain * 34.0f) * 2.2f;
    float halo = exp(-dMain * 9.5f) * 0.95f;

    // Secondary forked arc branch
    float subCenter = ((Noise1D(u * 14.0f + tStep * 2.1f + 7.0f) - 0.5f) * 0.85f) * pinch;
    float dSub = abs(v - subCenter);
    float subCore = exp(-dSub * 40.0f) * 0.75f;

    float endFade = smoothstep(0.0f, 0.08f, u) * smoothstep(1.0f, 0.92f, u);
    float energy = (core + halo + subCore) * endFade;
    float alpha = saturate(energy * g_Color.a);
    if (alpha <= 0.005f) discard;

    float3 col = lerp(g_Color.rgb, float3(1.0f, 0.99f, 0.95f), saturate(core * 0.65f));
    return float4(col * (energy * 1.45f), alpha);
}
