//=============================================================================
// Surface/Outline.vs.hlsl
// Distance-Adaptive Skinned Inverted-Hull Neon Outline Vertex Shader (SM 6.0)
//=============================================================================

cbuffer OutlineCB : register(b0)
{
    float4x4 g_ViewProj;
    float4x4 g_World;
    float4x4 g_WorldInvTranspose;
    float4   g_CameraPos;    // xyz: cameraPosWS, w: hasSkinning
    float4   g_OutlineColor; // rgb: linear color, a: alpha
    float4   g_Params;       // x: widthMeters, y: distanceAdaptive(0/1), z: zBias, w: glowIntensity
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
    float3 worldNorm = mul((float3x3)g_WorldInvTranspose, localNorm);
    float normLen = length(worldNorm);
    worldNorm = (normLen > 1e-4f) ? (worldNorm / normLen) : float3(0.0f, 1.0f, 0.0f);

    float dist = length(g_CameraPos.xyz - worldPos.xyz);
    float distFactor = (g_Params.y > 0.5f) ? clamp(dist * 0.14f, 0.65f, 3.0f) : 1.0f;
    float extrude = max(g_Params.x, 0.0f) * distFactor;

    worldPos.xyz += worldNorm * extrude;

    float4 clipPos = mul(g_ViewProj, worldPos);
    clipPos.z += g_Params.z * 0.0004f * clipPos.w;
    o.PositionCS = clipPos;
    return o;
}
