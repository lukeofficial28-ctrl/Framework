//=============================================================================
// VFX/GroundFissure.vs.hlsl
// Generic Ground-Projected Molten / Astral Fissure Crater Decal (SM 6.0)
//=============================================================================

cbuffer GroundFissureCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_PosRadius;   // xyz: ground world pos, w: radius
    float4   g_CoreColor;   // rgb: outer magma/crack color, a: ageRatio (0..1)
    float4   g_HotColor;    // rgb: inner incandescent core color, a: timeSec
    float4   g_Extra;       // x: seed, y: glowIntensity, zw: unused
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float2 LocalUV    : TEXCOORD0; // [-1, +1]
};

VSOutput VSMain(uint vertexId : SV_VertexID)
{
    static const float2 kQuad[6] =
    {
        float2(-1.0f, -1.0f), float2( 1.0f, -1.0f), float2( 1.0f,  1.0f),
        float2(-1.0f, -1.0f), float2( 1.0f,  1.0f), float2(-1.0f,  1.0f)
    };

    float2 p = kQuad[vertexId % 6u];
    float r = g_PosRadius.w;
    float3 wp = float3(
        g_PosRadius.x + p.x * r,
        g_PosRadius.y + 0.045f,
        g_PosRadius.z + p.y * r);

    VSOutput o;
    o.PositionCS = mul(g_ViewProj, float4(wp, 1.0f));
    o.LocalUV = p;
    return o;
}
