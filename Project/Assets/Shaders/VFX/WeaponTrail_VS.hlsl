// Weapon Slash Ribbon Trail Vertex Shader (SM 6.0 / HDR)
cbuffer TrailCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_TrailParams; // x: time, y: scrollSpeed, z: dissolveStrength, w: unused
};

struct VSInput
{
    float3 Position : POSITION;
    float2 UV       : TEXCOORD0; // x: 0 (head/newest) -> 1 (tail/oldest), y: 0 (sword base) -> 1 (sword tip)
    float4 Color    : COLOR0;    // rgb: HDR emissive color, a: alpha
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float2 UV         : TEXCOORD0;
    float4 Color      : COLOR0;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    output.PositionCS = mul(g_ViewProj, float4(input.Position, 1.0f));
    output.UV = input.UV;
    output.Color = input.Color;
    return output;
}
