//=============================================================================
// Surface/HexBarrier.ps.hlsl
// GPU-Instanced Translucent Hexagonal Honeycomb Energy Field & Gate PS (SM 6.0)
// Matches E:\FrameworkDx12 cyan perimeter walls & golden-amber locked gates!
//=============================================================================

cbuffer HexBarrierFrameCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_TimeParams; // x: timeSec
};

struct HexBarrierInstance
{
    float4 Center;
    float4 RightSpan; // w: worldWidth
    float4 UpSpan;    // w: worldHeight
    float4 Color;     // rgb: base neon color, a: opacity
    float4 Style;     // x: isGateLock, y: hexScale, z: glowIntensity
};

StructuredBuffer<HexBarrierInstance> g_Panels : register(t0);

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float2 UV         : TEXCOORD0;
    float2 WorldXY    : TEXCOORD1;
    nointerpolation uint PanelIdx : TEXCOORD2;
};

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

float4 PSMain(VSOutput input) : SV_TARGET
{
    HexBarrierInstance panel = g_Panels[input.PanelIdx];
    float time = g_TimeParams.x;
    float isGate = panel.Style.x;
    float hexScale = max(panel.Style.y, 0.25f);
    float glowMul = max(panel.Style.z, 0.5f);

    float2 hex = HexGrid(input.WorldXY * hexScale);
    float edgeDist = hex.x;
    float cellHash = hex.y;

    float lineWidth = lerp(0.055f, 0.075f, isGate);
    float hexLine = 1.0f - smoothstep(lineWidth * 0.35f, lineWidth, edgeDist);
    float hexHalo = exp(-edgeDist * 16.0f) * 0.42f;

    float wave = 0.5f + 0.5f * sin(input.WorldXY.y * 0.85f - time * lerp(1.8f, 3.6f, isGate) + cellHash * 6.283f);
    float cellFill = (0.08f + 0.14f * wave * smoothstep(0.35f, 0.95f, cellHash)) * lerp(0.75f, 1.35f, isGate);

    float scanPos = frac(time * lerp(0.18f, 0.42f, isGate));
    float scanBand = exp(-abs(input.UV.y - scanPos) * lerp(18.0f, 12.0f, isGate)) * lerp(0.45f, 0.95f, isGate);

    float edgeU = min(input.UV.x, 1.0f - input.UV.x) * panel.RightSpan.w;
    float edgeV = min(input.UV.y, 1.0f - input.UV.y) * panel.UpSpan.w;
    float borderThickness = lerp(0.16f, 0.24f, isGate);
    float borderMask = max(
        1.0f - smoothstep(borderThickness * 0.25f, borderThickness, edgeU),
        1.0f - smoothstep(borderThickness * 0.25f, borderThickness, edgeV));
    float borderGlow = exp(-min(edgeU, edgeV) * lerp(6.0f, 3.8f, isGate)) * lerp(0.55f, 1.15f, isGate);

    float verticalFade = (isGate > 0.5f) ? 1.0f : (1.0f - smoothstep(0.78f, 1.0f, input.UV.y) * 0.45f);

    float energy = (hexLine * 0.95f + hexHalo + cellFill + scanBand + borderMask * 1.45f + borderGlow) * verticalFade;
    float3 hotCore = lerp(panel.Color.rgb, float3(1.0f, 0.98f, 0.92f), saturate(borderMask * 0.65f + hexLine * 0.30f + scanBand * 0.45f));

    float3 hdrColor = hotCore * (energy * glowMul);
    float alpha = saturate((hexLine * 0.72f + cellFill * 0.85f + borderMask * 0.92f + borderGlow * 0.45f + scanBand * 0.40f) * panel.Color.a * verticalFade);
    if (alpha <= 0.004f) discard;

    return float4(hdrColor, alpha);
}
