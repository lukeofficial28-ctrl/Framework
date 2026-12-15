//=============================================================================
// VFX/ParticleFormation.ps.hlsl
// Faceted Crystal Cube Swarm & Fresnel Multi-Stop Core Pixel Shader (SM 6.0)
//=============================================================================

cbuffer FormationCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_CameraPosTime;
    float4   g_ColorA;
    float4   g_ColorB;
    float4   g_ColorC;
    float4   g_CoreParams;
};

struct VSOutput
{
    float4 PositionCS  : SV_POSITION;
    float3 WorldPos    : TEXCOORD2;
    float3 NormalWS    : NORMAL0;
    float4 PrimaryCol  : COLOR0;
    float3 AccentCol   : TEXCOORD1;
    float3 RimCol      : TEXCOORD3;
    float  IsCore      : TEXCOORD0;
};

float4 PSMain(VSOutput input) : SV_TARGET
{
    if (input.PrimaryCol.a <= 0.01f) discard;

    float3 N = normalize(input.NormalWS);
    float3 V = normalize(g_CameraPosTime.xyz - input.WorldPos);
    float fresnel = pow(1.0f - saturate(dot(N, V)), (input.IsCore > 0.5f) ? 2.1f : 2.6f);

    float3 L1 = normalize(float3(0.42f, 0.85f, -0.32f));
    float3 L2 = normalize(float3(-0.65f, -0.25f, 0.72f));
    float keyLight = saturate(dot(N, L1));
    float fillLight = saturate(dot(N, L2));

    if (input.IsCore > 0.5f)
    {
        float heightGrad = saturate(N.y * 0.5f + 0.5f);
        float pulse = 0.90f + 0.14f * sin(g_CameraPosTime.w * 5.2f + input.WorldPos.y * 4.0f);
        float3 gradCol = (heightGrad < 0.5f)
            ? lerp(input.PrimaryCol.rgb * 0.72f, input.AccentCol, heightGrad * 2.0f)
            : lerp(input.AccentCol, input.RimCol, (heightGrad - 0.5f) * 2.0f);
        float3 col = gradCol * (0.78f + keyLight * 0.35f) + input.RimCol * (fresnel * 1.15f);
        return float4(col * pulse, 1.0f);
    }

    float faceMix = saturate(keyLight * 0.65f + fillLight * 0.30f);
    float3 col = lerp(input.PrimaryCol.rgb * 0.75f, input.AccentCol, faceMix * 0.68f);
    col += input.RimCol * (fresnel * 0.55f);
    return float4(col, input.PrimaryCol.a);
}
