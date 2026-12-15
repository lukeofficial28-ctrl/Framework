// Weapon Slash Ribbon Trail Pixel Shader (UV Scroll + Noise Dissolve + HDR Glow, SM 6.0)
cbuffer TrailCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_TrailParams; // x: time, y: scrollSpeed, z: dissolveStrength, w: unused
};

struct PSInput
{
    float4 PositionCS : SV_POSITION;
    float2 UV         : TEXCOORD0;
    float4 Color      : COLOR0;
};

float Hash21(float2 p)
{
    p = frac(p * float2(234.34f, 435.345f));
    p += dot(p, p + 34.23f);
    return frac(p.x * p.y);
}

float ValueNoise(float2 uv)
{
    float2 i = floor(uv);
    float2 f = frac(uv);
    f = f * f * (3.0f - 2.0f * f);

    float a = Hash21(i);
    float b = Hash21(i + float2(1.0f, 0.0f));
    float c = Hash21(i + float2(0.0f, 1.0f));
    float d = Hash21(i + float2(1.0f, 1.0f));

    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float u = saturate(input.UV.x); // 0 = newest blade edge, 1 = oldest fading tail
    float v = saturate(input.UV.y); // 0 = sword base, 1 = sword tip

    // Scroll noise along trail arc
    float2 scrollUV = float2(u * 5.0f - g_TrailParams.x * g_TrailParams.y, v * 3.5f);
    float n1 = ValueNoise(scrollUV);
    float n2 = ValueNoise(scrollUV * 2.4f + float2(1.7f, -0.9f));
    float noise = n1 * 0.65f + n2 * 0.35f;

    // Sleek full-arc blade silhouette with hot razor leading edge + swirling energy wisps
    float baseFade = smoothstep(0.0f, 0.30f, v);
    float tipFade  = 1.0f - smoothstep(0.88f, 1.0f, v);
    float edgeMask = baseFade * tipFade;
    float razorCore = pow(smoothstep(0.56f, 0.92f, v) * tipFade, 1.45f);
    float energyStreak = smoothstep(0.45f, 0.85f, n2) * smoothstep(0.25f, 0.88f, v) * (1.0f - u * 0.7f);

    // Rich persistent ribbon tail + crisp leading flash
    float tailFade = pow(1.0f - u, 1.45f) * smoothstep(0.0f, 0.04f, u);

    // Progressive dissolve carving away tail into glowing energy filaments
    float dissolveMask = smoothstep(u * g_TrailParams.z - 0.14f, u * g_TrailParams.z + 0.22f, noise + razorCore * 0.50f);

    float alpha = saturate(input.Color.a * edgeMask * tailFade * dissolveMask * 0.96f);
    if (alpha < 0.015f)
    {
        discard;
    }

    // Vivid HDR slash ribbon: blazing white-hot razor tip + saturated bloom-catching blade aura
    float3 baseTint = input.Color.rgb * (1.15f + energyStreak * 0.85f + noise * 0.25f);
    float3 whiteHot = lerp(input.Color.rgb * 1.8f, float3(2.8f, 2.8f, 3.0f), 0.58f) * razorCore * (1.0f - u * 0.55f);
    float3 hdrColor = baseTint + whiteHot;
    return float4(hdrColor, alpha);
}
