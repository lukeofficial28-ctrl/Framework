//=============================================================================
// VFX/HoloRing.vs.hlsl
// Ground Hologram Ring Vertex Shader (Lock-On Ring / Intro Circle / AoE Telegraph)
//=============================================================================

cbuffer HoloRingCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_CenterRadius; // xyz: world pos, w: radius
    float4   g_Color;        // rgb: neon color, a: opacity
    float4   g_Params;       // x: mode(0=LockOn,1=Intro,2=Telegraph), y: timeSec, z: progress, w: glowIntensity
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float2 LocalPos   : TEXCOORD0; // -1..+1
};

VSOutput VSMain(uint vertexId : SV_VertexID)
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

    float2 c = kCorners[vertexId % 6u];
    float r = max(g_CenterRadius.w, 0.1f);
    float3 worldPos = g_CenterRadius.xyz + float3(c.x * r, 0.045f, c.y * r);

    VSOutput o;
    o.PositionCS = mul(g_ViewProj, float4(worldPos, 1.0f));
    o.LocalPos = c;
    return o;
}
