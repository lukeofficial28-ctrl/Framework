// Infinite XZ Editor Grid Shader with Accurate Depth Output (Shader Model 6.0 / DXC)
cbuffer GridCB : register(b0)
{
    float4x4 g_ViewProj;
    float4x4 g_InvViewProj;
    float4   g_CameraPos;   // xyz: camera pos, w: unused
    float4   g_GridParams;  // x: minor scale (1.0), y: major scale (10.0), z: fade distance, w: unused
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float3 NearPoint  : TEXCOORD0;
    float3 FarPoint   : TEXCOORD1;
};

float3 UnprojectPoint(float x, float y, float z)
{
    float4 p = mul(g_InvViewProj, float4(x, y, z, 1.0f));
    return p.xyz / p.w;
}

VSOutput VSMain(uint vertexId : SV_VertexID)
{
    const float2 kQuadPos[6] =
    {
        float2(-1.0f, -1.0f),
        float2(-1.0f,  1.0f),
        float2( 1.0f,  1.0f),
        float2(-1.0f, -1.0f),
        float2( 1.0f,  1.0f),
        float2( 1.0f, -1.0f)
    };

    float2 p = kQuadPos[vertexId];
    VSOutput output;
    output.PositionCS = float4(p.x, p.y, 0.0f, 1.0f);
    output.NearPoint = UnprojectPoint(p.x, p.y, 0.0f);
    output.FarPoint = UnprojectPoint(p.x, p.y, 1.0f);
    return output;
}

struct PSOutput
{
    float4 Color : SV_TARGET;
    float  Depth : SV_DEPTH;
};

float4 ComputeGridColor(float3 worldPos, float scale, float lineWidth, float3 baseRgb)
{
    float2 coord = worldPos.xz / scale;
    float2 derivative = fwidth(coord);
    float2 grid = abs(frac(coord - 0.5f) - 0.5f) / max(derivative, float2(1e-5f, 1e-5f));
    float lineFactor = min(grid.x, grid.y);
    float alpha = 1.0f - saturate(lineFactor / lineWidth);

    float4 color = float4(baseRgb, alpha);

    // Refined sleek World X axis (red, Z == 0) and World Z axis (blue, X == 0) without distracting thick bands
    float minX = min(fwidth(worldPos.x), 0.35f);
    float minZ = min(fwidth(worldPos.z), 0.35f);
    if (abs(worldPos.z) < 0.022f + minZ * 0.65f)
    {
        color = float4(0.85f, 0.24f, 0.28f, max(alpha, 0.78f));
    }
    if (abs(worldPos.x) < 0.022f + minX * 0.65f)
    {
        color = float4(0.24f, 0.52f, 0.92f, max(alpha, 0.78f));
    }

    return color;
}

PSOutput PSMain(VSOutput input)
{
    float denom = input.FarPoint.y - input.NearPoint.y;
    if (abs(denom) < 1e-6f)
    {
        discard;
    }

    float t = -input.NearPoint.y / denom;
    if (t <= 0.0f)
    {
        discard;
    }

    float3 worldPos = input.NearPoint + t * (input.FarPoint - input.NearPoint);

    float4 clipPos = mul(g_ViewProj, float4(worldPos, 1.0f));
    float ndcDepth = clipPos.z / clipPos.w;
    if (ndcDepth < 0.0f || ndcDepth > 1.0f)
    {
        discard;
    }

    float dist = length(worldPos.xz - g_CameraPos.xz);
    float fadeDist = max(g_GridParams.z, 10.0f);
    float fade = 1.0f - smoothstep(fadeDist * 0.25f, fadeDist, dist);

    float4 minorGrid = ComputeGridColor(worldPos, max(g_GridParams.x, 0.1f), 1.05f, float3(0.24f, 0.30f, 0.40f));
    minorGrid.a *= 0.42f;

    float4 majorGrid = ComputeGridColor(worldPos, max(g_GridParams.y, 1.0f), 1.35f, float3(0.38f, 0.48f, 0.64f));
    majorGrid.a *= 0.78f;

    float4 combined = (majorGrid.a >= minorGrid.a) ? majorGrid : minorGrid;
    combined.a *= fade;
    if (combined.a < 0.01f)
    {
        discard;
    }

    PSOutput output;
    output.Color = combined;
    output.Depth = ndcDepth;
    return output;
}
