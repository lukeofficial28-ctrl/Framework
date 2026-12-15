//=============================================================================
// Surface/Outline.ps.hlsl
// Distance-Adaptive Neon Outline Pixel Shader (HDR Bloom compatible, SM 6.0)
//=============================================================================

cbuffer OutlineCB : register(b0)
{
    float4x4 g_ViewProj;
    float4x4 g_World;
    float4x4 g_WorldInvTranspose;
    float4   g_CameraPos;
    float4   g_OutlineColor;
    float4   g_Params; // w: glowIntensity
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
};

float4 PSMain(VSOutput input) : SV_TARGET
{
    if (g_OutlineColor.a <= 0.01f) discard;
    float glow = max(g_Params.w, 0.1f);
    return float4(g_OutlineColor.rgb * glow, g_OutlineColor.a);
}
