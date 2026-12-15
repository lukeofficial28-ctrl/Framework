//=============================================================================
// Surface/HexBarrier.vs.hlsl
// GPU-Instanced Hexagonal Honeycomb Energy Wall & Passage Barrier VS (SM 6.0)
// Renders ALL perimeter walls & locked gates in a single DrawInstanced call!
//=============================================================================

cbuffer HexBarrierFrameCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_TimeParams; // x: timeSec
};

struct HexBarrierInstance
{
    float4 Center;    // xyz: world center, w: unused
    float4 RightSpan; // xyz: world right axis * halfWidth, w: worldWidth
    float4 UpSpan;    // xyz: world up axis * halfHeight, w: worldHeight
    float4 Color;     // rgb: base neon color, a: opacity
    float4 Style;     // x: isGateLock, y: hexScale, z: glowIntensity, w: unused
};

StructuredBuffer<HexBarrierInstance> g_Panels : register(t0);

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float2 UV         : TEXCOORD0;
    float2 WorldXY    : TEXCOORD1;
    nointerpolation uint PanelIdx : TEXCOORD2;
};

VSOutput VSMain(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID)
{
    static const float2 kCorners[6] =
    {
        float2(-1.0f, -1.0f),
        float2(-1.0f,  1.0f),
        float2( 1.0f,  1.0f),
        float2(-1.0f, -1.0f),
        float2( 1.0f,  1.0f),
        float2( 1.0f, -1.0f)
    };

    HexBarrierInstance panel = g_Panels[instanceId];
    float2 c = kCorners[vertexId % 6u];
    float3 worldPos = panel.Center.xyz + panel.RightSpan.xyz * c.x + panel.UpSpan.xyz * c.y;

    VSOutput o;
    o.PositionCS = mul(g_ViewProj, float4(worldPos, 1.0f));
    o.UV = c * 0.5f + 0.5f;
    o.WorldXY = float2(o.UV.x * panel.RightSpan.w, o.UV.y * panel.UpSpan.w);
    o.PanelIdx = instanceId;
    return o;
}
