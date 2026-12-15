//=============================================================================
// VFX/AuraShell.vs.hlsl
// Skin-Tight Skinned Cyber-Hex Nanosuit Scan Coating Vertex Shader (SM 6.0)
//=============================================================================

cbuffer AuraShellCB : register(b0)
{
    float4x4 g_ViewProj;
    float4x4 g_World;
    float4x4 g_WorldInvTranspose;
    float4   g_CameraPos;      // xyz: cameraPosWS, w: hasSkinning
    float4   g_PrimaryColor;   // rgb: primary cyber neon, w: opacity
    float4   g_SecondaryColor; // rgb: accent highlight, w: glowIntensity
    float4   g_ShellParams;    // x: extrudeWidth, y: baseY, z: sweepProgress (<0 = rim mode), w: timeSec
    float4   g_FlowParams;     // x: flowSpeed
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
    float3 LocalPos   : TEXCOORD0;
    float  RelHeight  : TEXCOORD1;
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
    float3 worldNorm = normalize(mul((float3x3)g_WorldInvTranspose, localNorm));

    // Microscopic skin-tight offset (paired with Rasterizer DepthBias) so silhouette stays razor-sleek!
    float extrude = clamp(g_ShellParams.x, 0.0005f, 0.0045f);
    worldPos.xyz += worldNorm * extrude;

    o.PositionCS = mul(g_ViewProj, worldPos);
    o.WorldPos = worldPos.xyz;
    o.WorldNorm = worldNorm;
    o.LocalPos = input.Position;
    o.RelHeight = worldPos.y - g_ShellParams.y;
    return o;
}
