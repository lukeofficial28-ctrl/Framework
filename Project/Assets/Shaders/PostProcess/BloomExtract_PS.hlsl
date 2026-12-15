// HDR Bloom Bright-Pass Extraction Pixel Shader (5-Tap Karis Average + Soft Knee Threshold, SM 6.0)
cbuffer PostProcessCB : register(b0)
{
    float4 g_BloomParams; // x: threshold, y: softKnee, z: bloomIntensity, w: exposure
    float4 g_BlurParams;  // xy: full-res invResolution (texelSize)
};

Texture2D<float4> g_HDRSceneTex : register(t0);
SamplerState      g_LinearClamp : register(s0);

struct PSInput
{
    float4 PositionCS : SV_POSITION;
    float2 UV         : TEXCOORD0;
};

float KarisWeight(float3 c)
{
    float luma = dot(c, float3(0.2126f, 0.7152f, 0.0722f));
    return 1.0f / (1.0f + max(luma, 0.0f));
}

float4 PSMain(PSInput input) : SV_TARGET
{
    // 5-tap Karis-weighted downsample suppresses specular fireflies & shimmering edges
    float2 tx = g_BlurParams.xy;
    float3 c0 = g_HDRSceneTex.Sample(g_LinearClamp, input.UV).rgb;
    float3 c1 = g_HDRSceneTex.Sample(g_LinearClamp, input.UV + float2(-tx.x, -tx.y)).rgb;
    float3 c2 = g_HDRSceneTex.Sample(g_LinearClamp, input.UV + float2( tx.x, -tx.y)).rgb;
    float3 c3 = g_HDRSceneTex.Sample(g_LinearClamp, input.UV + float2(-tx.x,  tx.y)).rgb;
    float3 c4 = g_HDRSceneTex.Sample(g_LinearClamp, input.UV + float2( tx.x,  tx.y)).rgb;

    float w0 = KarisWeight(c0) * 0.50f;
    float w1 = KarisWeight(c1) * 0.125f;
    float w2 = KarisWeight(c2) * 0.125f;
    float w3 = KarisWeight(c3) * 0.125f;
    float w4 = KarisWeight(c4) * 0.125f;
    float3 color = (c0 * w0 + c1 * w1 + c2 * w2 + c3 * w3 + c4 * w4) / max(w0 + w1 + w2 + w3 + w4, 1e-5f);

    float brightness = max(color.r, max(color.g, color.b));
    float threshold = max(g_BloomParams.x, 0.35f);
    float knee = max(g_BloomParams.y, 1e-4f);
    float soft = clamp(brightness - threshold + knee, 0.0f, 2.0f * knee);
    soft = (soft * soft) / (4.0f * knee);

    float contribution = max(soft, brightness - threshold) / max(brightness, 1e-5f);
    float3 extracted = color * max(contribution, 0.0f);
    extracted = min(extracted, float3(3.8f, 3.8f, 3.8f));
    return float4(extracted, 1.0f);
}
