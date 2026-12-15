// Separable 9-Tap Gaussian Blur Pixel Shader (SM 6.0)
cbuffer PostProcessCB : register(b0)
{
    float4 g_BloomParams;
    float4 g_BlurParams; // xy: step = texelSize * direction (horizontal or vertical)
};

Texture2D<float4> g_InputTex    : register(t0);
SamplerState      g_LinearClamp : register(s0);

struct PSInput
{
    float4 PositionCS : SV_POSITION;
    float2 UV         : TEXCOORD0;
};

float4 PSMain(PSInput input) : SV_TARGET
{
    static const float kWeights[5] = { 0.227027f, 0.1945946f, 0.1216216f, 0.054054f, 0.016216f };

    float2 stepUV = g_BlurParams.xy;
    float3 accum = g_InputTex.Sample(g_LinearClamp, input.UV).rgb * kWeights[0];

    [unroll]
    for (int i = 1; i < 5; ++i)
    {
        float2 offset = stepUV * (float)i * 1.5f;
        accum += g_InputTex.Sample(g_LinearClamp, input.UV + offset).rgb * kWeights[i];
        accum += g_InputTex.Sample(g_LinearClamp, input.UV - offset).rgb * kWeights[i];
    }

    return float4(accum, 1.0f);
}
