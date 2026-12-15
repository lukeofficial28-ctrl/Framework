//=============================================================================
// UI/TitleCore.ps.hlsl
// Standalone HDR Title Scene Shader (SM 6.0):
//   - SF Ruined Cityscape Skyline + Orbital Light Pillars + Perspective Grid + Embers
//   - 3D SDF Raymarched Astral Core + Metaball Orbs + Neon Box Cage + Dual 3D Torus Rings
//   - 60-Tick Astrolabe Dial + Live Bloom Glow + Warp Supernova Transition
//=============================================================================

cbuffer TitleCoreCB : register(b0)
{
    float4 g_PrimaryColor;   // rgb: theme primary, a: unused
    float4 g_SecondaryColor; // rgb: theme secondary, a: unused
    float4 g_CoreColor;      // rgb: bright core tint, a: unused
    float4 g_TimeParams;     // x: time, y: introProgress, z: settingsBlend, w: warpProgress
    float4 g_ViewParams;     // x: width, y: height, z: mouseNormX, w: mouseNormY
    float4 g_GlowParams;     // x: hoverEnergy, y: bloomPreview, z: coreCenterXNorm, w: unused
};

struct PSInput
{
    float4 PositionCS : SV_POSITION;
    float2 UV         : TEXCOORD0;
};

float2x2 Rot2D(float a)
{
    float s = sin(a);
    float c = cos(a);
    return float2x2(c, -s, s, c);
}

float Hash11(float p)
{
    p = frac(p * 0.1031f);
    p *= p + 33.33f;
    p *= p + p;
    return frac(p);
}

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

//-----------------------------------------------------------------------------
// 3D SDF Primitives (Astral Energy Core)
//-----------------------------------------------------------------------------
float SmoothMin(float a, float b, float k)
{
    float h = saturate(0.5f + 0.5f * (b - a) / k);
    return lerp(b, a, h) - k * h * (1.0f - h);
}

float SdOctahedron(float3 p, float s)
{
    p = abs(p);
    return (p.x + p.y + p.z - s) * 0.57735027f;
}

float SdTorus(float3 p, float2 t)
{
    float2 q = float2(length(p.xz) - t.x, p.y);
    return length(q) - t.y;
}

float SdBoxFrame(float3 p, float3 b, float e)
{
    p = abs(p) - b;
    float3 q = abs(p + e) - e;
    return min(min(
        length(max(float3(p.x, q.y, q.z), 0.0f)) + min(max(p.x, max(q.y, q.z)), 0.0f),
        length(max(float3(q.x, p.y, q.z), 0.0f)) + min(max(q.x, max(p.y, q.z)), 0.0f)),
        length(max(float3(q.x, q.y, p.z), 0.0f)) + min(max(q.x, max(q.y, p.z)), 0.0f));
}

float2 MapCore(float3 pos, float time, float energy, float warpT)
{
    float speedMul = 1.0f + energy * 0.65f + warpT * 4.5f;
    float t = time * 0.65f * speedMul;

    float3 cp = pos;
    cp.xz = mul(cp.xz, Rot2D(t * 0.70f));
    cp.xy = mul(cp.xy, Rot2D(t * 0.45f));
    float twist = sin(t * 0.90f) * 0.65f + warpT * 2.5f;
    cp.xz = mul(cp.xz, Rot2D(cp.y * twist));

    float pulse = 1.0f + 0.05f * sin(time * 2.6f) - warpT * 0.32f;
    float dCore = SmoothMin(SdOctahedron(cp, 0.96f * pulse), length(cp) - 0.68f * pulse, 0.25f);
    dCore += sin(cp.x * 9.0f + time * 2.5f) * sin(cp.y * 9.0f - time * 2.0f) * sin(cp.z * 9.0f) * 0.018f;

    float dOrbs = 1e5f;
    [unroll]
    for (int i = 0; i < 3; ++i)
    {
        float fi = float(i) * 2.0943951f;
        float orbitR = lerp(1.12f, 0.45f, warpT);
        float3 orbPos = float3(
            cos(t * 1.15f + fi) * orbitR,
            sin(t * 1.60f + fi * 1.5f) * 0.48f,
            sin(t * 1.15f + fi) * orbitR);
        dOrbs = min(dOrbs, length(pos - orbPos) - 0.16f);
    }

    float2 res = float2(SmoothMin(dCore, dOrbs, 0.32f), 0.0f);

    float3 r1p = pos;
    r1p.xy = mul(r1p.xy, Rot2D(0.55f + t * 0.55f));
    r1p.yz = mul(r1p.yz, Rot2D(-0.40f + t * 0.35f));
    float dRing1 = SdTorus(r1p, float2(1.42f * (1.0f - warpT * 0.25f), 0.032f));

    float3 r2p = pos;
    r2p.xz = mul(r2p.xz, Rot2D(-t * 0.62f));
    r2p.xy = mul(r2p.xy, Rot2D(1.15f - t * 0.28f));
    float dRing2 = SdTorus(r2p, float2(1.68f * (1.0f - warpT * 0.20f), 0.022f));

    float3 fp = pos;
    fp.xz = mul(fp.xz, Rot2D(-t * 0.30f));
    fp.yz = mul(fp.yz, Rot2D(t * 0.22f));
    float dCage = SdBoxFrame(fp, float3(0.92f, 0.92f, 0.92f) * (1.0f - warpT * 0.30f), 0.028f);

    float dMech = min(min(dRing1, dRing2), dCage);
    if (dMech < res.x) res = float2(dMech, 1.0f);
    return res;
}

float3 CalcCoreNormal(float3 p, float time, float energy, float warpT)
{
    const float2 e = float2(0.0025f, -0.0025f);
    return normalize(
        e.xyy * MapCore(p + e.xyy, time, energy, warpT).x +
        e.yyx * MapCore(p + e.yyx, time, energy, warpT).x +
        e.yxy * MapCore(p + e.yxy, time, energy, warpT).x +
        e.xxx * MapCore(p + e.xxx, time, energy, warpT).x);
}

float3 RenderAstrolabe(float2 p, float time, float energy, float warpT, float bloomNorm)
{
    float r = length(p);
    float a = atan2(p.y, p.x);
    float3 ringsCol = 0.0f;
    float speed = 1.0f + energy * 0.8f + warpT * 3.0f;
    float haloMul = min(bloomNorm, 2.6f);

    float r1 = 0.84f - warpT * 0.18f;
    float d1 = abs(r - r1);
    float arc1 = smoothstep(0.15f, 0.25f, sin(a * 3.0f + time * 0.45f * speed));
    ringsCol += g_PrimaryColor.rgb * ((smoothstep(0.0055f, 0.001f, d1) + exp(-d1 * 70.0f) * 0.35f * haloMul) * (0.28f + 0.72f * arc1)) * 0.85f;

    float r2 = 0.74f - warpT * 0.15f;
    float d2 = abs(r - r2);
    float tick = smoothstep(0.72f, 0.92f, cos(a * 60.0f - time * 0.22f * speed));
    float majorTick = smoothstep(0.95f, 0.995f, cos(a * 12.0f - time * 0.22f * speed));
    float tickMask = smoothstep(0.022f, 0.002f, d2) * tick * 0.42f +
                     smoothstep(0.042f, 0.003f, d2) * majorTick * (0.65f + 0.25f * haloMul);
    ringsCol += lerp(g_SecondaryColor.rgb, g_CoreColor.rgb, majorTick) * tickMask;

    float r3 = 0.62f - warpT * 0.12f;
    float d3 = abs(r - r3);
    float pulse = pow(saturate(0.5f + 0.5f * cos(a * 2.0f - time * 1.4f * speed)), 6.0f);
    float ring3 = smoothstep(0.0045f, 0.0008f, d3) * (0.22f + 0.95f * pulse) + exp(-d3 * 55.0f) * pulse * 0.48f * haloMul;
    ringsCol += lerp(g_PrimaryColor.rgb, g_CoreColor.rgb, pulse * 0.75f) * ring3;

    float axisLine = min(abs(p.x), abs(p.y));
    float crossBand = smoothstep(0.0035f, 0.0008f, axisLine) * smoothstep(0.66f, 0.70f, r) * (1.0f - smoothstep(0.88f, 0.92f, r));
    ringsCol += g_CoreColor.rgb * crossBand * 0.55f;

    [unroll]
    for (int i = 0; i < 2; ++i)
    {
        float ang = time * (i == 0 ? 0.65f : -0.48f) * speed + float(i) * 3.14159f;
        float rad = (i == 0) ? r1 : r3;
        float sd = length(p - float2(cos(ang), sin(ang)) * rad);
        float dotGlow = exp(-sd * lerp(44.0f, 22.0f, saturate(bloomNorm * 0.45f))) * 0.95f * haloMul + smoothstep(0.018f, 0.004f, sd);
        ringsCol += g_CoreColor.rgb * dotGlow;
    }
    return ringsCol;
}

float3 EvalSkyline(float2 uv, float horizonY, float scaleX, float maxHeight, float seed, float time)
{
    float h = horizonY - uv.y;
    if (h < -0.35f) return float3(1.0f, 0.0f, 0.0f);

    float sx = uv.x * scaleX + seed * 13.7f;
    float colIdx = floor(sx);
    float localX = frac(sx);
    float r0 = Hash11(colIdx + seed * 31.1f);
    float r1 = Hash11(colIdx * 1.73f + seed * 19.3f);
    float r2 = Hash11(colIdx * 2.91f + seed * 7.7f);

    float marginL = 0.05f + r1 * 0.14f;
    float marginR = 0.95f - r2 * 0.14f;
    float tilt = (r0 > 0.68f) ? ((r1 - 0.5f) * 0.42f) : 0.0f;
    float shearedX = localX + max(h, 0.0f) * tilt * 2.5f;
    bool inX = (shearedX >= marginL && shearedX <= marginR);

    float baseH = (0.04f + pow(r0, 1.35f) * maxHeight) * step(0.16f, r1);
    float roofSlope = (r2 - 0.5f) * 0.085f * (shearedX - 0.5f);
    float rubble = (ValueNoise(float2(sx * 9.0f, seed * 5.0f)) - 0.5f) * 0.032f;
    float crater = smoothstep(0.12f, 0.0f, abs(shearedX - (0.3f + r2 * 0.4f))) * step(0.55f, r0) * 0.055f;
    float topH = max(0.0f, baseH + roofSlope + rubble - crater);

    float mask = (inX && h >= 0.0f && h <= topH) ? 1.0f : 0.0f;
    float rim = mask * smoothstep(0.014f, 0.0f, topH - h);

    float win = 0.0f;
    if (mask > 0.5f && h > 0.02f && h < topH - 0.018f)
    {
        float2 wg = float2(shearedX * 14.0f, h * 90.0f);
        float2 wc = floor(wg);
        float2 wf = frac(wg);
        float wHash = Hash21(wc + float2(colIdx * 3.1f, seed * 17.0f));
        float box = step(0.28f, wf.x) * step(wf.x, 0.72f) * step(0.32f, wf.y) * step(wf.y, 0.68f);
        float flicker = 0.7f + 0.3f * sin(time * (1.5f + wHash * 3.0f) + wHash * 20.0f);
        win = box * step(0.91f, wHash) * flicker;
    }
    return float3(mask, rim, win);
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float2 uv = input.UV;
    float time = g_TimeParams.x;
    float introT = saturate(g_TimeParams.y);
    float settingsT = saturate(g_TimeParams.z);
    float warpT = saturate(g_TimeParams.w);
    float aspect = max(g_ViewParams.x, 1.0f) / max(g_ViewParams.y, 1.0f);
    float hoverE = saturate(g_GlowParams.x);
    float bloomNorm = max(g_GlowParams.y, 0.08f);

    // 1. Background Sky + Atmospheric Horizon + Orbital Light Beams
    float horizonY = 0.805f;
    float3 skyTop = float3(0.012f, 0.014f, 0.028f);
    float3 skyHor = g_PrimaryColor.rgb * 0.22f + g_SecondaryColor.rgb * 0.12f + float3(0.02f, 0.016f, 0.025f);
    float horDist = abs(uv.y - horizonY);
    float3 bgCol = lerp(skyTop, skyHor, exp(-horDist * 3.6f));
    bgCol += g_PrimaryColor.rgb * exp(-horDist * 26.0f) * 0.36f * (0.7f + 0.3f * bloomNorm);

    // Orbital vertical light beams
    float beam1 = exp(-abs(uv.x - 0.56f) * 68.0f) * 0.42f + exp(-abs(uv.x - 0.56f) * 14.0f) * 0.12f;
    float beam2 = exp(-abs(uv.x - 0.72f) * 42.0f) * 0.32f + exp(-abs(uv.x - 0.72f) * 9.0f) * 0.14f;
    bgCol += (g_PrimaryColor.rgb * 0.7f + g_CoreColor.rgb * 0.4f) * (beam1 + beam2) * bloomNorm;

    // 2. Two-Layer Ruined Cityscape Skyline
    float3 skyBack = EvalSkyline(uv, horizonY, 28.0f, 0.27f, 1.7f, time);
    float3 skyFront = EvalSkyline(uv, horizonY, 19.0f, 0.21f, 4.3f, time);
    bgCol = lerp(bgCol, float3(0.025f, 0.020f, 0.028f) + g_PrimaryColor.rgb * (skyBack.y * 0.35f + skyBack.z * 0.45f), skyBack.x * 0.85f);
    bgCol = lerp(bgCol, float3(0.010f, 0.010f, 0.016f) + g_PrimaryColor.rgb * (skyFront.y * 0.55f + skyFront.z * 0.85f), skyFront.x);

    // 3. Perspective Tactical Floor Grid below horizon
    if (uv.y > horizonY)
    {
        float py = max(uv.y - horizonY, 0.002f);
        float z = 0.24f / py;
        float gx = (uv.x - 0.5f) * aspect * z;
        float2 cell = abs(frac(float2(gx * 0.95f, z * 0.65f - time * 0.25f)) - 0.5f);
        float lineMask = max(smoothstep(0.47f, 0.495f, cell.x), smoothstep(0.47f, 0.495f, cell.y));
        float fade = exp(-z * 0.14f) * smoothstep(0.0f, 0.03f, py);
        bgCol += g_PrimaryColor.rgb * lineMask * fade * 0.42f;
    }

    // 4. Rising Glowing Embers
    [unroll]
    for (int e = 0; e < 12; ++e)
    {
        float fe = float(e);
        float ex = frac(Hash11(fe * 5.3f + 1.1f) + sin(time * 0.6f + fe) * 0.018f);
        float ey = 1.0f - frac(Hash11(fe * 9.7f + 2.3f) + time * (0.045f + Hash11(fe * 3.1f) * 0.05f));
        float2 dp = (uv - float2(ex, ey)) * float2(aspect, 1.0f);
        float d = length(dp);
        float alpha = sin(ey * 3.14159f);
        bgCol += lerp(g_PrimaryColor.rgb, g_CoreColor.rgb, 0.5f) * exp(-d * 145.0f) * alpha * 0.65f * bloomNorm;
    }

    // 5. Right-Side 3D SDF Raymarched Astral Core + Astrolabe Rings
    float coreCenterX = lerp(g_GlowParams.z, 0.725f, settingsT);
    float2 coreP = (uv - float2(coreCenterX, 0.50f)) * 2.0f;
    coreP.x *= aspect;
    coreP *= 1.18f;

    float radialDist = length(coreP);
    float coreVis = 1.0f - smoothstep(0.84f, 1.25f, radialDist);

    float3 coreCol = 0.0f;
    if (coreVis > 0.001f)
    {
        float coronaDecay = lerp(3.4f, 1.85f, saturate(bloomNorm * 0.42f));
        float haloDecay   = lerp(1.9f, 0.95f, saturate(bloomNorm * 0.42f));
        coreCol += g_PrimaryColor.rgb * exp(-radialDist * coronaDecay) * (0.48f + 0.35f * hoverE + warpT * 1.4f) * bloomNorm;
        coreCol += g_SecondaryColor.rgb * exp(-radialDist * haloDecay) * (0.22f + 0.18f * hoverE) * bloomNorm;
        coreCol += RenderAstrolabe(coreP, time, hoverE, warpT, bloomNorm) * (0.80f + 0.35f * hoverE);

        float yaw   = (g_ViewParams.z - 0.5f) * 0.90f;
        float pitch = (g_ViewParams.w - 0.5f) * 0.60f;
        float3 ro = float3(0.0f, 0.0f, -4.15f);
        float3 rd = normalize(float3(coreP * 0.85f, 1.75f));
        ro.yz = mul(ro.yz, Rot2D(pitch)); rd.yz = mul(rd.yz, Rot2D(pitch));
        ro.xz = mul(ro.xz, Rot2D(yaw));   rd.xz = mul(rd.xz, Rot2D(yaw));

        float tDist = 0.0f;
        float matId = -1.0f;
        float accumGlow = 0.0f;
        bool hit = false;

        [loop]
        for (int i = 0; i < 48; ++i)
        {
            float2 dRes = MapCore(ro + rd * tDist, time, hoverE, warpT);
            accumGlow += 0.015f / (0.042f + dRes.x * dRes.x * 14.0f);
            if (dRes.x < 0.003f) { hit = true; matId = dRes.y; break; }
            tDist += max(dRes.x * 0.88f, 0.015f);
            if (tDist > 8.5f) break;
        }

        if (hit)
        {
            float3 hitPos = ro + rd * tDist;
            float3 N = CalcCoreNormal(hitPos, time, hoverE, warpT);
            float3 V = -rd;
            float3 L1 = normalize(float3(0.65f, 0.75f, -0.55f));
            float3 L2 = normalize(float3(-0.75f, -0.35f, -0.40f));
            float ndl1 = saturate(dot(N, L1));
            float ndl2 = saturate(dot(N, L2));
            float fresnel = pow(saturate(1.0f - saturate(dot(N, V))), 3.0f);
            float spec1 = pow(saturate(dot(N, normalize(L1 + V))), 36.0f);
            float spec2 = pow(saturate(dot(N, normalize(L2 + V))), 20.0f);

            float3 R = reflect(-V, N);
            float3 envCol = lerp(g_SecondaryColor.rgb * 0.55f, g_PrimaryColor.rgb * 1.25f, smoothstep(-0.3f, 0.8f, R.y));
            float3 surfCol;
            if (matId < 0.5f)
            {
                float internalPulse = 0.5f + 0.5f * sin(length(hitPos) * 7.5f - time * 3.5f);
                surfCol = lerp(float3(0.05f, 0.05f, 0.09f), g_SecondaryColor.rgb * 0.42f, ndl2)
                        + g_PrimaryColor.rgb * (ndl1 * 0.65f + internalPulse * 0.42f)
                        + envCol * (0.34f + fresnel * 1.05f)
                        + g_CoreColor.rgb * (spec1 * 1.55f + spec2 * 0.50f + pow(fresnel, 1.8f) * 1.05f);
            }
            else
            {
                surfCol = float3(0.10f, 0.11f, 0.16f)
                        + envCol * 0.65f
                        + g_PrimaryColor.rgb * (fresnel * 1.45f + ndl1 * 0.55f)
                        + g_CoreColor.rgb * (spec1 * 1.85f);
            }
            surfCol = lerp(surfCol, g_CoreColor.rgb * 2.4f, warpT * 0.85f);
            coreCol = surfCol + coreCol * 0.28f;
        }

        float3 volCol = lerp(g_PrimaryColor.rgb, g_CoreColor.rgb, saturate(accumGlow * 0.25f + bloomNorm * 0.14f));
        float bloomDrive = pow(max(bloomNorm, 0.0f), 1.15f);
        coreCol += volCol * accumGlow * 0.16f * bloomDrive * (1.0f + hoverE * 0.45f + warpT * 1.8f);

        float anamorphic = exp(-abs(coreP.y) * lerp(22.0f, 11.0f, saturate(bloomNorm * 0.45f)))
                         * exp(-abs(coreP.x) * 2.0f) * 0.34f * max(bloomNorm - 0.1f, 0.0f);
        coreCol += lerp(g_PrimaryColor.rgb, g_CoreColor.rgb, 0.55f) * anamorphic;
        coreCol *= coreVis * smoothstep(0.0f, 0.85f, introT);
    }

    float3 finalHDR = bgCol + coreCol;

    // 6. Warp Supernova Flash (Title -> Stage1)
    if (warpT > 0.001f)
    {
        float burst = exp(-radialDist * lerp(4.5f, 0.45f, warpT)) * warpT * 3.8f;
        float whiteOut = smoothstep(0.45f, 1.0f, warpT);
        finalHDR += lerp(g_PrimaryColor.rgb, g_CoreColor.rgb, 0.65f) * burst;
        finalHDR = lerp(finalHDR, float3(2.8f, 2.7f, 2.5f), whiteOut * whiteOut);
    }

    // Smooth startup fade-in from obsidian
    finalHDR *= smoothstep(0.0f, 0.35f, introT);

    return float4(finalHDR, 1.0f);
}
