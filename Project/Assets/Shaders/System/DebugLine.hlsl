// 3D Debug Wireframe Line Shader (Shader Model 6.0 / DXC)
cbuffer DebugLineCB : register(b0)
{
    float4x4 g_ViewProj;
};

struct VSInput
{
    float3 Position : POSITION;
    float4 Color    : COLOR0;
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float4 Color      : COLOR0;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    output.PositionCS = mul(g_ViewProj, float4(input.Position, 1.0f));
    output.Color = input.Color;
    return output;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
    return input.Color;
}
