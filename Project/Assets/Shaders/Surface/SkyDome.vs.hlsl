// Procedural Atmospheric SkyDome Vertex Shader (Fullscreen Triangle at z = 1.0, SM 6.0)
cbuffer SkyDomeCB : register(b0)
{
    float4x4 g_InvViewProj;
    float4   g_CameraPos;      // xyz: camera world pos, w: timeSec
    float4   g_SunDir;         // xyz: direction toward sun, w: sunIntensity
    float4   g_SkyZenith;      // rgb: upper sky color
    float4   g_SkyHorizon;     // rgb: lower horizon fog color
    float4   g_HorizonGlow;    // rgb: warm/astral horizon accent
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float3 ViewRayWS  : TEXCOORD0;
};

VSOutput VSMain(uint vertexId : SV_VertexID)
{
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);
    float2 ndc = float2(uv.x * 2.0f - 1.0f, 1.0f - uv.y * 2.0f);

    float4 farClip = float4(ndc.x, ndc.y, 1.0f, 1.0f);
    float4 farWorld = mul(farClip, g_InvViewProj);
    farWorld.xyz /= max(abs(farWorld.w), 1e-5f);

    VSOutput output;
    output.PositionCS = float4(ndc.x, ndc.y, 1.0f, 1.0f);
    output.ViewRayWS = farWorld.xyz - g_CameraPos.xyz;
    return output;
}
