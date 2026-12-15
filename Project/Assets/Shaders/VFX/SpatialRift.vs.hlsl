//=============================================================================
// VFX/SpatialRift.vs.hlsl
// 3D Dimensional Reality-Tear Slash Vertex Shader (SM 6.0)
//=============================================================================

cbuffer SpatialRiftCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_CenterTime;     // xyz: centerWS, w: timeSec
    float4   g_AxisU;          // xyz: slashDir * halfLen, w: ageNorm
    float4   g_AxisV;          // xyz: perpDir  * halfWidth, w: curveAmount
    float4   g_PrimaryColor;   // rgb: primary HDR edge, w: glowIntensity
    float4   g_SecondaryColor; // rgb: chromatic secondary edge, w: seed
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float2 LocalUV    : TEXCOORD0; // x: -1..1 along slash, y: -1..1 across width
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

    float2 uv = kCorners[vertexId];
    float3 worldPos = g_CenterTime.xyz + g_AxisU.xyz * uv.x + g_AxisV.xyz * uv.y;

    VSOutput o;
    o.PositionCS = mul(g_ViewProj, float4(worldPos, 1.0f));
    o.LocalUV = uv;
    return o;
}
