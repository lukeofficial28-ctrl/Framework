// Fast Approximate Anti-Aliasing (FXAA 3.11) Pass (SM 6.0)
cbuffer PostProcessCB : register(b0)
{
    float4 g_BloomParams;
    float4 g_BlurParams;  // xy: invResolution (1/width, 1/height)
    float4 g_GradeParams;
    float4 g_VignetteColor;
};

Texture2D<float4> g_SourceTex   : register(t0);
SamplerState      g_LinearClamp : register(s0);

struct PSInput
{
    float4 PositionCS : SV_POSITION;
    float2 UV         : TEXCOORD0;
};

float Luma(float3 rgb)
{
    return dot(rgb, float3(0.299f, 0.587f, 0.114f));
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float2 texel = g_BlurParams.xy;
    float3 rgbM  = g_SourceTex.Sample(g_LinearClamp, input.UV).rgb;
    float3 rgbNW = g_SourceTex.Sample(g_LinearClamp, input.UV + float2(-texel.x, -texel.y)).rgb;
    float3 rgbNE = g_SourceTex.Sample(g_LinearClamp, input.UV + float2( texel.x, -texel.y)).rgb;
    float3 rgbSW = g_SourceTex.Sample(g_LinearClamp, input.UV + float2(-texel.x,  texel.y)).rgb;
    float3 rgbSE = g_SourceTex.Sample(g_LinearClamp, input.UV + float2( texel.x,  texel.y)).rgb;

    float lumaM  = Luma(rgbM);
    float lumaNW = Luma(rgbNW);
    float lumaNE = Luma(rgbNE);
    float lumaSW = Luma(rgbSW);
    float lumaSE = Luma(rgbSE);

    float lumaMin = min(lumaM, min(min(lumaNW, lumaNE), min(lumaSW, lumaSE)));
    float lumaMax = max(lumaM, max(max(lumaNW, lumaNE), max(lumaSW, lumaSE)));
    float range = lumaMax - lumaMin;

    if (range < max(0.0312f, lumaMax * 0.125f))
    {
        return float4(rgbM, 1.0f);
    }

    float2 dir;
    dir.x = -((lumaNW + lumaNE) - (lumaSW + lumaSE));
    dir.y =  ((lumaNW + lumaSW) - (lumaNE + lumaSE));

    float dirReduce = max((lumaNW + lumaNE + lumaSW + lumaSE) * (0.25f * 0.125f), 1.0f / 128.0f);
    float rcpDirMin = 1.0f / (min(abs(dir.x), abs(dir.y)) + dirReduce);
    dir = clamp(dir * rcpDirMin, float2(-8.0f, -8.0f), float2(8.0f, 8.0f)) * texel;

    float3 rgbA = 0.5f * (
        g_SourceTex.Sample(g_LinearClamp, input.UV + dir * (1.0f / 3.0f - 0.5f)).rgb +
        g_SourceTex.Sample(g_LinearClamp, input.UV + dir * (2.0f / 3.0f - 0.5f)).rgb);

    float3 rgbB = rgbA * 0.5f + 0.25f * (
        g_SourceTex.Sample(g_LinearClamp, input.UV + dir * -0.5f).rgb +
        g_SourceTex.Sample(g_LinearClamp, input.UV + dir *  0.5f).rgb);

    float lumaB = Luma(rgbB);
    float3 outRGB = (lumaB < lumaMin || lumaB > lumaMax) ? rgbA : rgbB;
    return float4(outRGB, 1.0f);
}
