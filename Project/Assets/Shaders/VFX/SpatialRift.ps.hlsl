//=============================================================================
// VFX/SpatialRift.ps.hlsl
// Cyber-Optical Sever Line & Digital Glitch-Slice Pixel Shader (SM 6.0)
// Matches EIDOLON // SEVER hard-edge SF aesthetic (HexBarrier / VoxelVortex / WeaponTrail):
//   - Hypersonic sweeping white-hot mono-molecular laser cut line
//   - Crisp chromatic phase-split rails + subtle hard-edge digital glitch blocks
//   - Sharp geometric micro-voxel glints detaching cleanly along the blade cut
//=============================================================================

cbuffer SpatialRiftCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_CenterTime;     // xyz: centerWS, w: timeSec
    float4   g_AxisU;          // xyz: slashDir * halfLen, w: ageNorm
    float4   g_AxisV;          // xyz: perpDir  * halfWidth, w: curveAmount
    float4   g_PrimaryColor;   // rgb: primary cyber neon (cyan/gold), w: glowIntensity
    float4   g_SecondaryColor; // rgb: chromatic accent (ice-white/gold), w: seed
};

struct PSInput
{
    float4 PositionCS : SV_POSITION;
    float2 LocalUV    : TEXCOORD0;
};

float Hash11(float p)
{
    p = frac(p * 0.1031f);
    p *= p + 33.33f;
    p *= p + p;
    return frac(p);
}

float Hash21(float2 p)
{
    p = frac(p * float2(127.1f, 311.7f));
    p += dot(p, p + 34.5f);
    return frac(p.x * p.y);
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float age  = saturate(g_AxisU.w);
    float time = g_CenterTime.w;
    float seed = g_SecondaryColor.w * 47.0f;

    // Fast hypersonic slice-in (draws across u: -1 -> +1 in first 14% of life) + crisp snap-out
    float headU = lerp(-1.15f, 1.35f, saturate(age / 0.14f));
    float drawnMask = 1.0f - smoothstep(headU - 0.18f, headU + 0.04f, input.LocalUV.x);
    float lifeFade  = (1.0f - smoothstep(0.45f, 1.0f, age)) * drawnMask;
    if (lifeFade < 0.005f)
    {
        discard;
    }

    float u = input.LocalUV.x;
    // Slight parabolic blade arc (clean surgical curve, never blobby)
    float curveOffset = g_AxisV.w * (1.0f - u * u);
    float v = input.LocalUV.y - curveOffset;

    // Razor-sharp tapering at both tips (u = +-1)
    float tipTaper = pow(saturate(1.0f - u * u), 0.85f);

    // Subtle quantized cyber-glitch jitter along discrete segments (hard-edge SF feel!)
    float segId = floor((u + 1.0f) * 18.0f + floor(time * 24.0f) * 0.0f);
    float segHash = Hash11(segId + seed);
    float glitchStep = (segHash > 0.74f) ? ((segHash - 0.74f) * 0.42f * (age * 1.4f)) : 0.0f;
    float glitchSign = (Hash11(segId * 2.3f + seed) > 0.5f) ? 1.0f : -1.0f;
    float vGlitch = v + glitchStep * glitchSign * tipTaper;

    // 1. Needle-Sharp Incandescent Optical Core (tightens as it decays, flashes bright on draw)
    float coreSharpness = lerp(38.0f, 92.0f, smoothstep(0.05f, 0.85f, age));
    float coreLine = exp(-abs(v) * coreSharpness / max(0.22f, tipTaper)) * tipTaper;

    // Blazing pinpoint tip spark racing along the blade cut head during draw-in
    float headDist = length(float2((u - headU) * 3.8f, v * 5.2f));
    float headFlare = exp(-headDist * 4.5f) * (1.0f - smoothstep(0.10f, 0.24f, age));

    // 2. Chromatic Phase-Split Optical Rails (clean RGB/dual-tone parallel micro-lines)
    float splitGap = (0.045f + 0.18f * smoothstep(0.06f, 0.85f, age)) * tipTaper;
    float railUpper = exp(-abs(vGlitch - splitGap) * 44.0f) * tipTaper;
    float railLower = exp(-abs(vGlitch + splitGap) * 44.0f) * tipTaper;

    // 3. Thin Anamorphic Optical Halo (clean horizontal light bleed, NOT muddy smoke)
    float opticalHalo = exp(-abs(v) * 11.5f) * tipTaper * (1.0f - smoothstep(0.25f, 0.90f, age)) * 0.42f;

    // 4. Crisp Digital Micro-Voxel / Glitch Dash Ticks detaching from the sever line
    float2 cellGrid = float2(u * 22.0f, (v - sign(v) * age * 0.48f) * 12.0f);
    float2 cellId = floor(cellGrid);
    float2 cellLocal = abs(frac(cellGrid) - 0.5f);
    float cellRand = Hash21(cellId + seed);
    float shardBox = step(cellLocal.x, 0.28f) * step(cellLocal.y, 0.16f);
    float shardBand = smoothstep(0.04f, 0.14f, abs(v)) * (1.0f - smoothstep(0.22f, 0.68f, abs(v)));
    float digitalShards = shardBox * step(0.86f, cellRand) * shardBand * tipTaper * smoothstep(0.04f, 0.22f, age);

    // 5. Fine Tech-Ruler Cross-Ticks along the cut (subtle EIDOLON // SEVER UI precision signature)
    float tickLine = exp(-abs(frac((u + 1.0f) * 7.0f) - 0.5f) * 36.0f) *
                     exp(-abs(v) * 20.0f) * tipTaper * step(0.62f, segHash) * (1.0f - age);

    float glow = max(0.5f, g_PrimaryColor.w);
    float3 primary = g_PrimaryColor.rgb;
    float3 secondary = g_SecondaryColor.rgb;
    float3 whiteHot = float3(0.96f, 0.99f, 1.00f);

    float3 hdrColor =
        whiteHot  * ((coreLine * 1.65f + headFlare * 2.2f) * glow) +
        primary   * ((railUpper * 1.10f + opticalHalo * 0.95f + tickLine * 0.80f) * glow) +
        secondary * ((railLower * 0.95f + digitalShards * 1.35f) * glow);

    float energy = coreLine + headFlare + (railUpper + railLower) * 0.65f + opticalHalo + digitalShards * 0.85f + tickLine * 0.5f;
    float alpha = saturate(energy) * lifeFade;
    if (alpha < 0.012f)
    {
        discard;
    }

    return float4(hdrColor * lifeFade, alpha);
}
