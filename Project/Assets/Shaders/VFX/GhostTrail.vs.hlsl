//=============================================================================
// VFX/GhostTrail.vs.hlsl
// Skinned Afterimage Hologram Ghost Vertex Shader (Dash / JustDodge / ULT, SM 6.0)
//=============================================================================

cbuffer GhostTrailCB : register(b0)
{
    float4x4 g_ViewProj;
    float4x4 g_World;
    float4x4 g_WorldInvTranspose;
    float4   g_CameraPos; // xyz: cameraPosWS, w: hasSkinning
    float4   g_TintAlpha; // rgb: linear hologram tint, a: fade alpha
};

cbuffer BoneMatricesCB : register(b1)
{
    float4x4 g_BoneMatrices[128];
};

struct VSInput
{
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float2 TexCoord : TEXCOORD0;
    float4 Color    : COLOR0;
    uint4  Joints   : BLENDINDICES0;
    float4 Weights  : BLENDWEIGHT0;
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float3 WorldPos   : POSITION0;
    float3 WorldNorm  : NORMAL0;
};

VSOutput VSMain(VSInput input)
{
    VSOutput o;

    float4 localPos = float4(input.Position, 1.0f);
    float3 localNorm = input.Normal;

    if (g_CameraPos.w > 0.5f)
    {
        uint j0 = min(input.Joints.x, 127u);
        uint j1 = min(input.Joints.y, 127u);
        uint j2 = min(input.Joints.z, 127u);
        uint j3 = min(input.Joints.w, 127u);

        float4x4 skinMat =
            g_BoneMatrices[j0] * input.Weights.x +
            g_BoneMatrices[j1] * input.Weights.y +
            g_BoneMatrices[j2] * input.Weights.z +
            g_BoneMatrices[j3] * input.Weights.w;

        localPos = mul(skinMat, localPos);
        localNorm = normalize(mul((float3x3)skinMat, localNorm));
    }

    float4 worldPos = mul(g_World, localPos);
    o.PositionCS = mul(g_ViewProj, worldPos);
    o.WorldPos = worldPos.xyz;
    o.WorldNorm = normalize(mul((float3x3)g_WorldInvTranspose, localNorm));
    return o;
}
