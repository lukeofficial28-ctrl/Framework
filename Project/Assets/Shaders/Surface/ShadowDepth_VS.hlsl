// Directional Shadow Map Depth-Only Vertex Shader with 128-Bone GPU Skinning (SM 6.0)
cbuffer ShadowFrameCB : register(b0)
{
    float4x4 g_LightViewProj;
};

cbuffer PerObjectCB : register(b1)
{
    float4x4 g_World;
    float4x4 g_WorldInvTranspose;
    float4   g_BaseColor;
    float4   g_MaterialParams; // z: hasSkinning
    float4   g_EmissiveColor;
};

cbuffer BoneMatricesCB : register(b2)
{
    float4x4 g_BoneMatrices[128];
};

struct InstanceData
{
    float4x4 World;
    float4x4 WorldInvTranspose;
};
StructuredBuffer<InstanceData> g_Instances : register(t3);

struct VSInput
{
    float3 Position   : POSITION;
    float3 Normal     : NORMAL;
    float2 TexCoord   : TEXCOORD0;
    float4 Color      : COLOR0;
    uint4  Joints     : BLENDINDICES0;
    float4 Weights    : BLENDWEIGHT0;
    uint   InstanceId : SV_InstanceID;
};

float4 VSMain(VSInput input) : SV_POSITION
{
    float4 localPos = float4(input.Position, 1.0f);
    float4x4 worldMat = g_World;

    if (g_MaterialParams.z < -0.5f)
    {
        worldMat = g_Instances[input.InstanceId].World;
    }
    else if (g_MaterialParams.z > 0.5f)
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
    }

    float4 worldPos = mul(worldMat, localPos);
    return mul(g_LightViewProj, worldPos);
}
