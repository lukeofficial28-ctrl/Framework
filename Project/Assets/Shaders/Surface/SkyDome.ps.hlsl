// Procedural Atmospheric SkyDome Pixel Shader (HDR Twilight / Astral Void Sky, SM 6.0)
cbuffer SkyDomeCB : register(b0)
{
    float4x4 g_InvViewProj;
    float4   g_CameraPos;      // xyz: camera world pos, w: timeSec
    float4   g_SunDir;         // xyz: direction toward sun, w: sunIntensity
    float4   g_SkyZenith;      // rgb: upper sky color
    float4   g_SkyHorizon;     // rgb: lower horizon fog color
    float4   g_HorizonGlow;    // rgb: warm/astral horizon accent
};

struct PSInput
{
    float4 PositionCS : SV_POSITION;
    float3 ViewRayWS  : TEXCOORD0;
};

float SkyHash(float2 p)
{
    p = frac(p * float2(127.1f, 311.7f));
    p += dot(p, p + 34.23f);
    return frac(p.x * p.y);
}

float SkyNoise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * (3.0f - 2.0f * f);
    float a = SkyHash(i);
    float b = SkyHash(i + float2(1.0f, 0.0f));
    float c = SkyHash(i + float2(0.0f, 1.0f));
    float d = SkyHash(i + float2(1.0f, 1.0f));
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float SkyFbm(float2 p)
{
    float v = 0.0f;
    float amp = 0.5f;
    float2x2 rot = float2x2(0.80f, -0.60f, 0.60f, 0.80f);
    [unroll]
    for (int i = 0; i < 4; ++i)
    {
        v += amp * SkyNoise(p);
        p = mul(rot, p) * 2.03f + float2(9.2f, 4.7f);
        amp *= 0.5f;
    }
    return v;
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float3 dir = normalize(input.ViewRayWS);
    float t = g_CameraPos.w;
    float up = dir.y;

    // Smooth vertical sky gradient seamlessly matching Standard3D horizon fog
    float zenithT = pow(saturate(up), 0.52f);
    float3 sky = lerp(g_SkyHorizon.rgb, g_SkyZenith.rgb, zenithT);

    // Subtle below-horizon ash/abyss darkening
    float belowT = saturate(-up * 4.5f);
    sky = lerp(sky, g_SkyHorizon.rgb * 0.45f, belowT);

    // Horizon atmospheric scattering band (warm ruined-city embers / astral glow)
    float horizBand = exp(-abs(up) * 7.5f);
    sky += g_HorizonGlow.rgb * (horizBand * 0.42f);

    // Sun / Astral core atmospheric halo
    float3 sunDir = normalize(g_SunDir.xyz);
    float sunDot = saturate(dot(dir, sunDir));
    float sunHalo = pow(sunDot, 10.0f) * 0.35f + pow(sunDot, 120.0f) * 1.15f;
    sky += lerp(g_HorizonGlow.rgb, float3(1.0f, 0.94f, 0.84f), 0.55f) * (sunHalo * g_SunDir.w);

    // High-altitude drifting cyber-twilight cloud strata
    if (up > 0.015f)
    {
        float2 cloudUV = dir.xz / (up + 0.16f) * 0.65f + float2(t * 0.012f, -t * 0.008f);
        float c1 = SkyFbm(cloudUV);
        float c2 = SkyFbm(cloudUV * 2.1f + float2(-t * 0.018f, 3.1f));
        float cloudDensity = smoothstep(0.42f, 0.78f, c1 * 0.70f + c2 * 0.30f);
        float cloudFade = smoothstep(0.015f, 0.22f, up) * (1.0f - smoothstep(0.65f, 0.98f, up) * 0.35f);

        float3 cloudDark = g_SkyZenith.rgb * 0.72f;
        float3 cloudLit = g_HorizonGlow.rgb * (0.45f + 0.55f * pow(sunDot, 3.0f)) + g_SkyHorizon.rgb * 0.65f;
        float3 cloudCol = lerp(cloudDark, cloudLit, smoothstep(0.35f, 0.75f, c2));
        sky = lerp(sky, cloudCol, cloudDensity * cloudFade * 0.62f);

        // Crisp faint upper-sky stars visible through clear patches
        float2 starCell = floor(dir.xz / max(up, 0.25f) * 110.0f);
        float starSeed = SkyHash(starCell);
        if (starSeed > 0.992f)
        {
            float twinkle = 0.55f + 0.45f * sin(t * (2.5f + frac(starSeed * 91.0f) * 4.0f) + starSeed * 62.0f);
            float starVis = smoothstep(0.18f, 0.55f, up) * (1.0f - cloudDensity * 0.85f);
            sky += float3(0.75f, 0.88f, 1.0f) * (twinkle * starVis * 0.65f);
        }
    }

    return float4(sky, 1.0f);
}
