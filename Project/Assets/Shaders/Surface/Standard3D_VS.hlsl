// Standard 3D Vertex Shader with 128-Bone GPU Skinning & Shadow Space Output (SM 6.0)
cbuffer PerFrameCB : register(b0)
{
    float4x4 g_ViewProj;
    float4x4 g_LightViewProj;
    float4   g_CameraPos;          // xyz: camera position, w: time
    float4   g_LightDirection;     // xyz: normalized ray direction FROM light, w: intensity
    float4   g_LightColor;         // rgb: directional light color, w: unused
    float4   g_AmbientSkyColor;    // rgb: sky hemisphere ambient, w: unused
    float4   g_AmbientGroundColor; // rgb: ground hemisphere ambient, w: unused
    float4   g_ShadowParams;       // x: texelSize (1/2048), y: bias, z: shadowStrength, w: enabled
};

cbuffer PerObjectCB : register(b1)
{
    float4x4 g_World;
    float4x4 g_WorldInvTranspose;
    float4   g_BaseColor;          // rgba
    float4   g_MaterialParams;     // x: metallic, y: roughness, z: hasSkinning, w: hasBaseColorTex
    float4   g_EmissiveColor;      // rgb: uniform hit-flash, w: hasEmissiveTex
    float4   g_EmissiveTint;       // rgb: emissive map tint, w: emissive map intensity
    float4   g_WeatheringParams;   // x: strength, y: slabSize, z: puddleStrength, w: crackStrength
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

struct VSOutput
{
    float4 PositionCS  : SV_POSITION;
    float3 PositionWS  : POSITION0;
    float3 NormalWS    : NORMAL0;
    float2 TexCoord    : TEXCOORD0;
    float4 VertexColor : COLOR0;
    float4 ShadowPosLS : TEXCOORD1;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;

    float4 localPos = float4(input.Position, 1.0f);
    float3 localNormal = input.Normal;

    float4x4 worldMat = g_World;
    float4x4 worldInvTransMat = g_WorldInvTranspose;

    if (g_MaterialParams.z < -0.5f)
    {
        // Hardware GPU-instanced static mesh batch
        InstanceData inst = g_Instances[input.InstanceId];
        worldMat = inst.World;
        worldInvTransMat = inst.WorldInvTranspose;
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
        localNormal = normalize(mul((float3x3)skinMat, localNormal));
    }

    float4 worldPos = mul(worldMat, localPos);
    output.PositionWS = worldPos.xyz;
    output.PositionCS = mul(g_ViewProj, worldPos);

    float3 worldNormal = normalize(mul((float3x3)worldInvTransMat, localNormal));
    output.NormalWS = worldNormal;

    // Slight normal offset prevents shadow acne on grazing slopes
    float4 shadowWorldPos = float4(worldPos.xyz + worldNormal * 0.025f, 1.0f);
    output.ShadowPosLS = mul(g_LightViewProj, shadowWorldPos);

    output.TexCoord = input.TexCoord;
    output.VertexColor = input.Color;
    return output;
}
