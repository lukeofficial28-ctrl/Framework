//=============================================================================
// VFX/GhostTrail.ps.hlsl
// Fresnel Hologram Afterimage Pixel Shader (SM 6.0)
//=============================================================================

cbuffer GhostTrailCB : register(b0)
{
    float4x4 g_ViewProj;
    float4x4 g_World;
    float4x4 g_WorldInvTranspose;
    float4   g_CameraPos;
    float4   g_TintAlpha;
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float3 WorldPos   : POSITION0;
    float3 WorldNorm  : NORMAL0;
};

float4 PSMain(VSOutput input) : SV_TARGET
{
    float alpha = saturate(g_TintAlpha.a);
    if (alpha <= 0.005f) discard;

    float3 N = normalize(input.WorldNorm);
    float3 V = normalize(g_CameraPos.xyz - input.WorldPos);
    float fresnel = pow(1.0f - abs(dot(N, V)), 2.2f);
    float scan = 0.78f + 0.22f * sin(input.WorldPos.y * 42.0f);

    float3 col = g_TintAlpha.rgb * (0.45f + fresnel * 2.4f) * scan;
    return float4(col, alpha * (0.35f + fresnel * 0.65f));
}
