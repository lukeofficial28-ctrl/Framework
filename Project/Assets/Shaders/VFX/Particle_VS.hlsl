// 3D Billboard Particle Vertex Shader with Procedural Shape Stretching (Shader Model 6.0 / DXC)
cbuffer ParticleCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_CameraRight; // xyz: camera right vector, w: time
    float4   g_CameraUp;    // xyz: camera up vector, w: unused
    float4   g_DepthParams; // x: nearZ, y: farZ, z: screenW, w: screenH
};

struct VSInput
{
    float3 CenterWS  : POSITION;
    float4 CornerUV  : TEXCOORD0; // xy: corner offset (-1..1), zw: uv (0..1)
    float4 Color     : COLOR0;
    float4 Params    : TEXCOORD1; // x: size, y: normalizedAge (0..1), z: rotationRad, w: dissolveStrength
    float4 ShapeExt  : TEXCOORD2; // x: shapeId (0..4), y: aspectX, z: thickness/sharpness/curve, w: unused
};

struct VSOutput
{
    float4 PositionCS       : SV_POSITION;
    float2 UV               : TEXCOORD0;
    float4 Color            : COLOR0;
    float  NormalizedAge    : TEXCOORD1;
    float  DissolveStrength : TEXCOORD2;
    float4 ShapeExt         : TEXCOORD3;
};

VSOutput VSMain(VSInput input)
{
    float s = sin(input.Params.z);
    float c = cos(input.Params.z);
    float aspectX = max(0.1f, input.ShapeExt.y);
    float2 corner = float2(input.CornerUV.x * aspectX, input.CornerUV.y);
    float2 rotated = float2(
        corner.x * c - corner.y * s,
        corner.x * s + corner.y * c) * input.Params.x;

    float3 worldPos = input.CenterWS +
        g_CameraRight.xyz * rotated.x +
        g_CameraUp.xyz * rotated.y;

    VSOutput output;
    output.PositionCS = mul(g_ViewProj, float4(worldPos, 1.0f));
    output.UV = input.CornerUV.zw;
    output.Color = input.Color;
    output.NormalizedAge = input.Params.y;
    output.DissolveStrength = input.Params.w;
    output.ShapeExt = input.ShapeExt;
    return output;
}
