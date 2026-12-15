// Final HDR Composite + Bloom + Selective Monochrome + Chromatic Aberration + Vignette + ACES (SM 6.0)
cbuffer PostProcessCB : register(b0)
{
    float4 g_BloomParams;   // x: threshold, y: softKnee, z: bloomIntensity, w: exposure
    float4 g_BlurParams;    // xy: invResolution, z: radialSpeedBlur(0..1)
    float4 g_GradeParams;   // x: desaturation(0..1), y: chromaticAberration, z: vignetteAdd, w: preserveEnergy
    float4 g_VignetteColor; // rgb: vignette tint, w: flashAmount
};

Texture2D<float4> g_HDRSceneTex : register(t0);
Texture2D<float4> g_BloomTex    : register(t1);
SamplerState      g_LinearClamp : register(s0);

struct PSInput
{
    float4 PositionCS : SV_POSITION;
    float2 UV         : TEXCOORD0;
};

float3 ACESFilmicToneMap(float3 x)
{
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float2 centered = input.UV - 0.5f;
    float ca = max(g_GradeParams.y, 0.0f);

    float3 hdrColor;
    if (ca > 0.0002f)
    {
        float2 shift = centered * ca;
        hdrColor.r = g_HDRSceneTex.Sample(g_LinearClamp, saturate(input.UV + shift)).r;
        hdrColor.g = g_HDRSceneTex.Sample(g_LinearClamp, input.UV).g;
        hdrColor.b = g_HDRSceneTex.Sample(g_LinearClamp, saturate(input.UV - shift)).b;
    }
    else
    {
        hdrColor = g_HDRSceneTex.Sample(g_LinearClamp, input.UV).rgb;
    }

    // Edge-weighted Radial Speed Blur (active only during Dash / Plunge / Flash Counter / ULT)
    float radialBlur = saturate(g_BlurParams.z);
    if (radialBlur > 0.001f)
    {
        float edgeMask = smoothstep(0.18f, 0.65f, length(centered));
        float stepScale = radialBlur * edgeMask * 0.048f;
        if (stepScale > 0.0005f)
        {
            float3 acc = hdrColor * 0.34f;
            acc += g_HDRSceneTex.Sample(g_LinearClamp, saturate(input.UV - centered * (stepScale * 0.35f))).rgb * 0.24f;
            acc += g_HDRSceneTex.Sample(g_LinearClamp, saturate(input.UV - centered * (stepScale * 0.70f))).rgb * 0.18f;
            acc += g_HDRSceneTex.Sample(g_LinearClamp, saturate(input.UV - centered * (stepScale * 1.05f))).rgb * 0.14f;
            acc += g_HDRSceneTex.Sample(g_LinearClamp, saturate(input.UV - centered * (stepScale * 1.40f))).rgb * 0.10f;
            hdrColor = acc;
        }
    }

    float3 bloomColor = g_BloomTex.Sample(g_LinearClamp, input.UV).rgb;

    float bloomIntensity = clamp(g_BloomParams.z, 0.0f, 1.85f);
    float exposure = max(g_BloomParams.w, 0.05f);

    float3 safeBloom = min(bloomColor * bloomIntensity, float3(2.4f, 2.4f, 2.4f));
    float3 combined = (hdrColor + safeBloom) * exposure;
    float3 toneMapped = ACESFilmicToneMap(combined);

    // Subtle Cinematic Split-Toning (cool obsidian shadows + subtle warm highlights)
    {
        float lumaTM = dot(toneMapped, float3(0.2126f, 0.7152f, 0.0722f));
        float3 shadowTint = float3(0.95f, 0.98f, 1.05f);
        float3 highlightTint = float3(1.03f, 1.01f, 0.98f);
        toneMapped *= lerp(shadowTint, highlightTint, smoothstep(0.18f, 0.78f, lumaTM));
        toneMapped = saturate(toneMapped);
    }

    // Selective Monochrome Desaturation (MISSION CLEAR / SIGNAL LOST):
    // Keeps high-saturation glowing energy (cyan voxel vortex, crimson alert, gold barriers) vivid
    // while draining the ruined stage world into dramatic silver-monochrome!
    float desat = saturate(g_GradeParams.x);
    if (desat > 0.001f)
    {
        float luma = dot(toneMapped, float3(0.2126f, 0.7152f, 0.0722f));
        float3 mono = float3(luma, luma, luma) * float3(0.96f, 0.98f, 1.02f);

        float hdrPeak = max(max(hdrColor.r, hdrColor.g), hdrColor.b);
        float maxC = max(max(toneMapped.r, toneMapped.g), toneMapped.b);
        float minC = min(min(toneMapped.r, toneMapped.g), toneMapped.b);
        float sat = (maxC > 0.001f) ? ((maxC - minC) / maxC) : 0.0f;

        float preserve = saturate(g_GradeParams.w);
        float keepColor = preserve * smoothstep(0.58f, 1.15f, hdrPeak) * smoothstep(0.12f, 0.36f, sat);
        toneMapped = lerp(toneMapped, mono, desat * (1.0f - keepColor));
    }

    // Cinematic Vignette (dark or crimson on SIGNAL LOST)
    float distSq = dot(centered, centered);
    float vigStrength = 0.25f + max(g_GradeParams.z, 0.0f) * 1.45f;
    float vigFactor = saturate(1.0f - distSq * vigStrength);
    toneMapped = lerp(g_VignetteColor.rgb * 0.35f, toneMapped, vigFactor);

    // Impact / Rank Stamp brief flash
    float flash = saturate(g_VignetteColor.w);
    toneMapped = lerp(toneMapped, float3(1.0f, 1.0f, 1.0f), flash * 0.55f);

    float3 srgb = pow(saturate(toneMapped), 1.0f / 2.2f);
    return float4(srgb, 1.0f);
}
