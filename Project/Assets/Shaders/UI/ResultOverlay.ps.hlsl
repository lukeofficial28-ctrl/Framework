//=============================================================================
// UI/ResultOverlay.ps.hlsl
// GPU Cinematic Result & Death Overlay Shader (MISSION CLEAR & SIGNAL LOST, SM 6.0):
//   - Top & Bottom Cinema Letterbox Bars with Glowing Hairline & Diagonal Scanlines
//   - Center-to-Top Sliding Frosted Glass Neon Banner with Edge Bloom & Glitch
//   - Telemetry Capsule Backing
//   - Double-Rimmed Glowing Hexagonal Rank Frame (S / A / B / C)
//=============================================================================

cbuffer ResultOverlayCB : register(b0)
{
    float4 g_PrimaryColor; // rgb: cyan (Clear) or crimson (Death), a: overall alpha
    float4 g_RankColor;    // rgb: S=Gold / A=Cyan / B=Violet / C=Silver, a: rankStampProgress(0..1)
    float4 g_Layout;       // x: aspect, y: bannerCenterY(0..1), z: letterboxFrac, w: isGameOver(0/1)
    float4 g_Anim;         // x: timeSec, y: bannerAlpha, z: telemetryAlpha, w: hexCenterX(0..1)
};

struct PSInput
{
    float4 PositionCS : SV_POSITION;
    float2 UV         : TEXCOORD0;
};

// Signed distance to a pointy/flat-top regular hexagon
float SdHexagon(float2 p, float r)
{
    const float3 k = float3(-0.866025404f, 0.5f, 0.577350269f);
    p = abs(p);
    p -= 2.0f * min(dot(k.xy, p), 0.0f) * k.xy;
    p -= float2(clamp(p.x, -k.z * r, k.z * r), r);
    return length(p) * sign(p.y);
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float2 uv = input.UV;
    float aspect = max(g_Layout.x, 1.0f);
    float time = g_Anim.x;
    float isDeath = g_Layout.w;
    float masterA = saturate(g_PrimaryColor.a);
    if (masterA <= 0.002f) discard;

    // Vivid flowing 2-tone Rank Gradient across banner, letterbox rim, telemetry pill & hex frame!
    float gradWave = saturate(uv.x * 0.78f + (1.0f - uv.y) * 0.22f + 0.08f * sin(time * 1.4f + uv.x * 3.14f));
    float3 accent = (isDeath > 0.5f)
        ? lerp(g_PrimaryColor.rgb, float3(1.0f, 0.42f, 0.18f), saturate(uv.x * 0.5f))
        : lerp(g_PrimaryColor.rgb, g_RankColor.rgb, gradWave);
    float3 outRGB = 0.0f;
    float outA = 0.0f;

    // Subtle glitch jitter on SIGNAL LOST
    float glitchX = 0.0f;
    if (isDeath > 0.5f)
    {
        float band = floor(uv.y * 42.0f);
        float trig = step(0.92f, frac(sin(band * 73.1f + floor(time * 14.0f) * 19.7f) * 43758.5453f));
        glitchX = (frac(sin(band * 17.3f + time * 31.0f) * 1234.5f) - 0.5f) * 0.018f * trig;
    }
    float2 guv = float2(uv.x + glitchX, uv.y);

    // -------------------------------------------------------------------------
    // 1. Top & Bottom Cinematic Letterbox Bars (Screenshots 6, 7 & 8)
    // -------------------------------------------------------------------------
    float barH = g_Layout.z; // ~0.095 on top, ~0.165 on bottom
    float botBarH = barH * 1.55f;
    float inTop = step(guv.y, barH);
    float inBot = step(1.0f - botBarH, guv.y);
    if (inTop > 0.5f || inBot > 0.5f)
    {
        float diag = 0.5f + 0.5f * sin((guv.x * aspect + guv.y) * 260.0f);
        float3 barCol = float3(0.03f, 0.04f, 0.06f) + accent * (0.045f + 0.035f * diag);
        outRGB = barCol;
        outA = 0.84f;
    }

    // Razor-sharp glowing hairline borders on top & bottom cinema bars
    float dTopLine = abs(guv.y - barH);
    float dBotLine = abs(guv.y - (1.0f - botBarH));
    float barLine = smoothstep(0.0032f, 0.0008f, min(dTopLine, dBotLine)) + exp(-min(dTopLine, dBotLine) * 180.0f) * 0.45f;
    if (barLine > 0.005f)
    {
        outRGB = lerp(outRGB, accent * 1.35f + float3(0.25f, 0.25f, 0.25f), saturate(barLine));
        outA = max(outA, saturate(barLine * 0.95f));
    }

    // -------------------------------------------------------------------------
    // 2. Sliding Architectural Obsidian Ribbon Banner (MISSION CLEAR / SIGNAL LOST)
    // -------------------------------------------------------------------------
    float bAlpha = saturate(g_Anim.y);
    if (bAlpha > 0.005f)
    {
        float bCenterY = g_Layout.y;
        float bHalfH = 0.054f;
        float dy = abs(guv.y - bCenterY);
        float dx = abs(guv.x - 0.5f);
        float horizFade = 1.0f - smoothstep(0.28f, 0.50f, dx);

        if (dy <= bHalfH + 0.016f && horizFade > 0.002f)
        {
            float inside = step(dy, bHalfH);
            float edgeY = abs(dy - bHalfH);
            float rimCore = smoothstep(0.0020f, 0.0005f, edgeY);
            float rimGlow = exp(-edgeY * 185.0f) * 0.42f;
            float rimLine = (rimCore + rimGlow) * horizFade;

            // Sleek dark obsidian ribbon with subtle gradient wash + clean light sweep
            float scan = 0.94f + 0.06f * sin(guv.y * 480.0f);
            float sweepPos = frac(time * 0.28f);
            float sweep = exp(-abs(guv.x - sweepPos) * 11.0f) * 0.22f;
            float3 glassFill = (float3(0.022f, 0.032f, 0.052f) + accent * (0.14f + sweep)) * scan;

            float layerA = inside * 0.72f * horizFade * bAlpha;
            outRGB = lerp(outRGB, glassFill, layerA);
            outA = max(outA, layerA);

            float rimA = saturate(rimLine) * bAlpha;
            float3 rimCol = lerp(accent * 1.25f, float3(0.95f, 0.98f, 1.0f), rimCore * 0.55f);
            outRGB = lerp(outRGB, rimCol, rimA);
            outA = max(outA, rimA);
        }
    }

    // 3. Telemetry backing is rendered cleanly by the resolution-scaled HUD card
    //    (removed hardcoded UV telemetry strip to eliminate shader/UI misalignment).

    // -------------------------------------------------------------------------
    // 4. Precision Double-Hexagon & Astrolabe Tick Rank Emblem
    // -------------------------------------------------------------------------
    float rankT = saturate(g_RankColor.a);
    if (isDeath < 0.5f && rankT > 0.005f)
    {
        float ease = 1.0f - pow(1.0f - rankT, 3.0f);
        float scaleBounce = lerp(1.60f, 1.0f, ease);
        float2 hexCenter = float2(g_Anim.w, g_Layout.y + 0.135f);
        float2 hp = float2((uv.x - hexCenter.x) * aspect, uv.y - hexCenter.y) / max(scaleBounce, 0.2f);
        float2 hpRot = float2(hp.y, hp.x);

        float dOuter = SdHexagon(hpRot, 0.088f);
        float dInner = SdHexagon(hpRot, 0.075f);
        float hexGrad = saturate((hp.y + 0.09f) / 0.18f);
        float3 rCol = lerp(g_RankColor.rgb, g_PrimaryColor.rgb, hexGrad * 0.68f);

        // Rotating precision astrolabe dial ring outside hexagon
        float rad = length(hp);
        float ang = atan2(hp.y, hp.x);
        float dialD = abs(rad - 0.106f);
        float ticks = smoothstep(0.78f, 0.94f, cos(ang * 48.0f + time * 0.45f));
        float majorTicks = smoothstep(0.96f, 0.996f, cos(ang * 6.0f + time * 0.45f));
        float dialMask = (smoothstep(0.006f, 0.001f, dialD) * ticks * 0.45f +
                          smoothstep(0.011f, 0.0015f, dialD) * majorTicks * 0.85f) * ease;
        if (dialMask > 0.002f)
        {
            outRGB = lerp(outRGB, rCol * 1.35f + float3(0.2f, 0.2f, 0.2f), saturate(dialMask));
            outA = max(outA, saturate(dialMask * 0.85f));
        }

        if (dOuter < 0.032f)
        {
            float fill = 1.0f - smoothstep(-0.0018f, 0.0018f, dOuter);
            float outerCore = 1.0f - smoothstep(0.0006f, 0.0024f, abs(dOuter));
            float outerRim = outerCore + exp(-abs(dOuter) * 95.0f) * 0.45f;
            float innerRim = 1.0f - smoothstep(0.0006f, 0.0018f, abs(dInner));

            outRGB = lerp(outRGB, float3(0.022f, 0.034f, 0.056f) + rCol * 0.18f, fill * 0.82f * ease);
            outA = max(outA, fill * 0.82f * ease);

            float rim = saturate(outerRim + innerRim * 0.65f) * ease;
            float3 rimTint = lerp(rCol * 1.35f, float3(0.96f, 0.98f, 1.0f), outerCore * 0.45f);
            outRGB = lerp(outRGB, rimTint, rim);
            outA = max(outA, rim);
        }

        // Expanding shockwave ring on rank impact
        if (rankT < 0.95f)
        {
            float waveR = 0.06f + rankT * 0.18f;
            float wave = exp(-abs(rad - waveR) * 75.0f) * (1.0f - rankT);
            outRGB += rCol * wave * 1.25f;
            outA = max(outA, saturate(wave));
        }
    }

    return float4(outRGB, saturate(outA * masterA));
}
