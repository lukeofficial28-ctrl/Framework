//=============================================================================
// VFX/AuraShell.ps.hlsl
// Skin-Tight Cyber-Hex Nanosuit Reconfiguration & Phase-Link Shader (SM 6.0)
// Matches EIDOLON // SEVER HexBarrier & TitleCore hard-edge SF visual language:
//   - Crisp triplanar hexagonal honeycomb micro-weave directly on the suit surface
//   - Mode 1 (sweepProgress >= 0): Razor-thin laser protocol scanline sweeping boots -> head
//     with individual hex cells flickering & locking in behind the scan head
//   - Mode 2 (sweepProgress < 0): Tight grazing Fresnel hex-rim circuit (zero body washout)
//=============================================================================

cbuffer AuraShellCB : register(b0)
{
    float4x4 g_ViewProj;
    float4x4 g_World;
    float4x4 g_WorldInvTranspose;
    float4   g_CameraPos;      // xyz: cameraPosWS, w: hasSkinning
    float4   g_PrimaryColor;   // rgb: primary cyber neon, w: opacity
    float4   g_SecondaryColor; // rgb: accent highlight, w: glowIntensity
    float4   g_ShellParams;    // x: extrudeWidth, y: baseY, z: sweepProgress (<0 = rim mode), w: timeSec
    float4   g_FlowParams;     // x: flowSpeed
};

struct PSInput
{
    float4 PositionCS : SV_POSITION;
    float3 WorldPos   : POSITION0;
    float3 WorldNorm  : NORMAL0;
    float3 LocalPos   : TEXCOORD0;
    float  RelHeight  : TEXCOORD1;
};

// Same exact mathematical HexGrid as Surface/HexBarrier.ps.hlsl for 100% cohesive art direction!
float2 HexGrid(float2 p)
{
    const float2 s = float2(1.0f, 1.7320508f);
    float4 hC = floor(float4(p, p - float2(0.5f, 1.0f)) / s.xyxy) + 0.5f;
    float4 h  = float4(p - hC.xy * s, p - (hC.zw + 0.5f) * s);
    float2 local = (dot(h.xy, h.xy) < dot(h.zw, h.zw)) ? h.xy : h.zw;
    float2 id    = (dot(h.xy, h.xy) < dot(h.zw, h.zw)) ? hC.xy : hC.zw;

    float2 ap = abs(local);
    float hexDist = max(dot(ap, normalize(s)), ap.x);
    float edgeDist = 0.5f - hexDist;
    float cellHash = frac(sin(dot(id, float2(127.1f, 311.7f))) * 43758.5453f);
    return float2(edgeDist, cellHash);
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float3 N = normalize(input.WorldNorm);
    float3 V = normalize(g_CameraPos.xyz - input.WorldPos);
    float NdotV = saturate(dot(N, V));

    // Tight high-contrast Fresnel so face/suit center stays sleek & readable
    float tightRim = pow(1.0f - NdotV, 3.1f);
    float midRim   = pow(1.0f - NdotV, 1.85f);

    float time = g_ShellParams.w;
    float flowSpd = g_FlowParams.x;
    float hNorm = saturate(input.RelHeight / 1.78f);

    // Dominant-axis planar projection in body space for distortion-free micro-hex weave
    float3 an = abs(N);
    float2 hexUV = (an.x > an.z) ? input.WorldPos.zy : input.WorldPos.xy;
    hexUV.y = input.RelHeight;
    float2 hex = HexGrid(hexUV * 17.5f);
    float edgeDist = hex.x;
    float cellHash = hex.y;

    float hexWire = 1.0f - smoothstep(0.030f, 0.085f, edgeDist);
    float cellPulse = smoothstep(0.45f, 0.92f, 0.5f + 0.5f * sin(time * abs(flowSpd) * 2.2f + cellHash * 6.283f));

    // Crisp horizontal micro-tech scanlines
    float microScan = 0.78f + 0.22f * step(0.45f, frac(input.RelHeight * 28.0f - time * flowSpd * 0.45f));

    float sweepProg = g_ShellParams.z;
    float energyMask = 0.0f;
    float hotLine = 0.0f;

    if (sweepProg >= 0.0f)
    {
        // Mode 1: Stance Swap Nanosuit Protocol Reconfiguration Sweep (boots -> head)
        float waveY = lerp(-0.08f, 1.12f, sweepProg);
        float d = hNorm - waveY;

        // Razor-thin leading laser scanline (~3.5% body height)
        hotLine = exp(-d * d * 420.0f);

        // Crisp trailing hex-weave cells illuminating right behind the laser ring & locking off
        float trailMask = smoothstep(-0.38f, -0.01f, d) * (1.0f - smoothstep(-0.01f, 0.05f, d));
        float cellActivate = step(cellHash * 0.55f, saturate(1.0f + d * 2.8f));
        float hexTrail = trailMask * (hexWire * 1.15f + cellActivate * 0.24f) * (0.45f + 0.55f * midRim);

        float endFade = 1.0f - smoothstep(0.76f, 1.0f, sweepProg);
        energyMask = (hotLine * (0.90f + 0.45f * midRim) + hexTrail) * endFade;
    }
    else
    {
        // Mode 2: Continuous Tactical Phase-Link / Overclock Rim (never washes out suit core!)
        // Keep head/face top gently attenuated so character expression/helmet stays crisp
        float headClean = 1.0f - smoothstep(0.84f, 0.98f, hNorm) * 0.45f;
        float movingBand = exp(-abs(frac(hNorm - time * flowSpd * 0.22f) - 0.5f) * 16.0f);
        float rimHex = tightRim * (0.55f + hexWire * 0.95f) + midRim * hexWire * (0.28f + 0.48f * cellPulse + 0.35f * movingBand);
        energyMask = rimHex * microScan * headClean;
    }

    float alpha = saturate(energyMask * g_PrimaryColor.w);
    if (alpha < 0.015f)
    {
        discard;
    }

    float glow = max(0.4f, g_SecondaryColor.w);
    float3 col = lerp(g_PrimaryColor.rgb, g_SecondaryColor.rgb, saturate(hotLine * 0.85f + hexWire * 0.35f));
    float3 hdrColor = col * (glow * (0.70f + hotLine * 0.95f + tightRim * 0.55f));
    return float4(hdrColor, alpha);
}
