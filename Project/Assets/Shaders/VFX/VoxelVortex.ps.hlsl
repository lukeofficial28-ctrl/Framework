//=============================================================================
// VFX/VoxelVortex.ps.hlsl
// Luminous Faceted Cube Vortex Pixel Shader with Rich Multi-Stop Rank Gradient (SM 6.0)
//=============================================================================

struct VSOutput
{
    float4 PositionCS  : SV_POSITION;
    float3 NormalWS    : NORMAL0;
    float4 CubeColor   : COLOR0;
    float3 AccentColor : TEXCOORD1;
    float  IsCore      : TEXCOORD0;
};

float4 PSMain(VSOutput input) : SV_TARGET
{
    if (input.CubeColor.a <= 0.01f) discard;

    float3 N = normalize(input.NormalWS);
    float3 L1 = normalize(float3(0.45f, 0.82f, -0.35f));
    float3 L2 = normalize(float3(-0.65f, -0.30f, 0.70f));

    // Faceted dual-tone gradient across cube faces keeps rich saturated hue without washing out to flat white
    float keyLight = saturate(dot(N, L1));
    float fillLight = saturate(dot(N, L2));
    float faceMix = saturate(keyLight * 0.68f + fillLight * 0.28f);

    float3 col = lerp(input.CubeColor.rgb * 0.78f, input.AccentColor, faceMix * lerp(0.55f, 0.75f, input.IsCore));
    col *= (0.82f + keyLight * 0.32f + input.IsCore * 0.18f);
    return float4(col, input.CubeColor.a);
}
