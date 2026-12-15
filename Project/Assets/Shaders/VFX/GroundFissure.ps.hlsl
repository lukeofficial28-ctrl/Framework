//=============================================================================
// VFX/GroundFissure.ps.hlsl
// Procedural Molten Fracture & Shockwave Crater Pixel Shader (SM 6.0)
//=============================================================================

cbuffer GroundFissureCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_PosRadius;
    float4   g_CoreColor;
    float4   g_HotColor;
    float4   g_Extra;
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float2 LocalUV    : TEXCOORD0;
};

float Hash21(float2 p)
{
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

float ValueNoise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0f - 2.0f * f);
    float a = Hash21(i);
    float b = Hash21(i + float2(1.0f, 0.0f));
    float c = Hash21(i + float2(0.0f, 1.0f));
    float d = Hash21(i + float2(1.0f, 1.0f));
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

float Fbm(float2 p)
{
    float v = 0.0f;
    float amp = 0.5f;
    for (int k = 0; k < 3; ++k)
    {
        v += ValueNoise(p) * amp;
        p = p * 2.07f + float2(11.3f, 7.1f);
        amp *= 0.5f;
    }
    return v;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
    float2 uv = input.LocalUV;
    float r = length(uv);
    if (r >= 1.0f) discard;

    float ageRatio = saturate(g_CoreColor.a);
    float time = g_HotColor.a;
    float seed = g_Extra.x;
    float glow = g_Extra.y;

    // Fast radial expansion on impact (0..0.12), slow burn-out fade (0.55..1.0)
    float expand = saturate(ageRatio / 0.10f);
    float easeExpand = 1.0f - pow(1.0f - expand, 3.0f);
    float fadeOut = 1.0f - smoothstep(0.45f, 1.0f, ageRatio);
    float maxR = max(0.15f, easeExpand);
    float nr = r / maxR;
    if (nr >= 1.0f) discard;

    // Angular + warped FBM radial fissure veins
    float ang = atan2(uv.y, uv.x) + seed * 6.28318f;
    float warp = Fbm(uv * 4.2f + float2(seed * 7.0f, seed * 3.0f)) - 0.5f;
    float angWarp = ang + warp * 1.15f;

    // Primary jagged cracks (7 radial arms) + secondary branching fractures (13 arms)
    float crack1 = 1.0f - abs(sin(angWarp * 3.5f + warp * 3.2f));
    crack1 = pow(saturate(crack1), 9.0f) * smoothstep(1.0f, 0.08f, nr);

    float crack2 = 1.0f - abs(sin(angWarp * 6.5f - warp * 4.5f + nr * 4.0f));
    crack2 = pow(saturate(crack2), 11.0f) * smoothstep(0.95f, 0.20f, nr);

    // Concentric fracture ring
    float ringNoise = Fbm(uv * 6.5f + seed * 5.0f);
    float shockRing = exp(-pow((nr - 0.62f + (ringNoise - 0.5f) * 0.16f) * 9.5f, 2.0f));

    // Incandescent crater core
    float centerHeat = pow(saturate(1.0f - nr * 1.25f), 2.4f);
    float pulse = 0.85f + 0.18f * sin(time * 7.5f + nr * 8.0f);

    float fissureMask = saturate(crack1 * 1.25f + crack2 * 0.85f + shockRing * 0.65f + centerHeat * 0.95f);
    float edgeMask = smoothstep(1.0f, 0.72f, nr);
    float alpha = saturate(fissureMask * edgeMask * fadeOut);
    if (alpha <= 0.01f) discard;

    // Charred scorch underglow -> Core magma -> Incandescent hot veins
    float hotMix = saturate(centerHeat * 0.85f + crack1 * 0.75f);
    float3 col = lerp(g_CoreColor.rgb, g_HotColor.rgb, hotMix) * glow * pulse;
    return float4(col, alpha);
}
