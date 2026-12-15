//=============================================================================
// VFX/ArcBolt.vs.hlsl
// Camera-Facing Electric Lightning Bolt Ribbon Vertex Shader (ULT / FlashCounter)
//=============================================================================

cbuffer ArcBoltCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_StartPos;  // xyz: world start, w: halfWidth
    float4   g_EndPos;    // xyz: world end, w: seed
    float4   g_CameraPos; // xyz: camera pos, w: timeSec
    float4   g_Color;     // rgb: electric HDR color, a: alpha
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float2 UV         : TEXCOORD0;
};

VSOutput VSMain(uint vertexId : SV_VertexID)
{
    static const float2 kUV[6] =
    {
        float2(0.0f, -1.0f),
        float2(0.0f,  1.0f),
        float2(1.0f,  1.0f),
        float2(0.0f, -1.0f),
        float2(1.0f,  1.0f),
        float2(1.0f, -1.0f)
    };

    float2 uv = kUV[vertexId % 6u];
    float3 p0 = g_StartPos.xyz;
    float3 p1 = g_EndPos.xyz;
    float3 dir = p1 - p0;
    float len = max(length(dir), 0.001f);
    dir /= len;

    float3 mid = lerp(p0, p1, uv.x);
    float3 toCam = normalize(g_CameraPos.xyz - mid);
    float3 side = cross(dir, toCam);
    float sideLen = length(side);
    side = (sideLen > 1e-4f) ? (side / sideLen) : float3(0.0f, 1.0f, 0.0f);

    float3 worldPos = mid + side * (uv.y * g_StartPos.w);

    VSOutput o;
    o.PositionCS = mul(g_ViewProj, float4(worldPos, 1.0f));
    o.UV = float2(uv.x, uv.y * 0.5f + 0.5f);
    return o;
}
