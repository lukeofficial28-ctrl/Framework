//=============================================================================
// VFX/ParticleFormation.vs.hlsl
// Generic GPU-Instanced 3D Crystal Cube Swarm + Luminous Multi-Stop Core (SM 6.0)
//=============================================================================

cbuffer FormationCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_CameraPosTime; // xyz: cameraPosWS, w: timeSec
    float4   g_ColorA;        // rgb: primary / bottom color, a: baseSize
    float4   g_ColorB;        // rgb: mid / accent color,     a: glowIntensity
    float4   g_ColorC;        // rgb: top / rim color,        a: mode (0=CubeSwarm, 1=CentralCore)
    float4   g_CoreParams;    // xyz: coreCenterWS,           w: coreSpinSpeed
};

StructuredBuffer<float4> g_Points : register(t0); // xyz = worldPos, w = scaleMultiplier

struct VSOutput
{
    float4 PositionCS  : SV_POSITION;
    float3 WorldPos    : TEXCOORD2;
    float3 NormalWS    : NORMAL0;
    float4 PrimaryCol  : COLOR0;
    float3 AccentCol   : TEXCOORD1;
    float3 RimCol      : TEXCOORD3;
    float  IsCore      : TEXCOORD0;
};

float Hash11(float n)
{
    return frac(sin(n * 127.1f + 311.7f) * 43758.5453f);
}

float3x3 RotAxis(float3 axis, float angle)
{
    float s = sin(angle);
    float c = cos(angle);
    float oc = 1.0f - c;
    return float3x3(
        oc * axis.x * axis.x + c,          oc * axis.x * axis.y - axis.z * s, oc * axis.z * axis.x + axis.y * s,
        oc * axis.x * axis.y + axis.z * s, oc * axis.y * axis.y + c,          oc * axis.y * axis.z - axis.x * s,
        oc * axis.z * axis.x - axis.y * s, oc * axis.y * axis.z + axis.x * s, oc * axis.z * axis.z + c);
}

VSOutput VSMain(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID)
{
    static const float3 kCubePos[36] =
    {
        float3(-0.5,-0.5, 0.5), float3( 0.5,-0.5, 0.5), float3( 0.5, 0.5, 0.5),
        float3(-0.5,-0.5, 0.5), float3( 0.5, 0.5, 0.5), float3(-0.5, 0.5, 0.5),
        float3( 0.5,-0.5,-0.5), float3(-0.5,-0.5,-0.5), float3(-0.5, 0.5,-0.5),
        float3( 0.5,-0.5,-0.5), float3(-0.5, 0.5,-0.5), float3( 0.5, 0.5,-0.5),
        float3( 0.5,-0.5, 0.5), float3( 0.5,-0.5,-0.5), float3( 0.5, 0.5,-0.5),
        float3( 0.5,-0.5, 0.5), float3( 0.5, 0.5,-0.5), float3( 0.5, 0.5, 0.5),
        float3(-0.5,-0.5,-0.5), float3(-0.5,-0.5, 0.5), float3(-0.5, 0.5, 0.5),
        float3(-0.5,-0.5,-0.5), float3(-0.5, 0.5, 0.5), float3(-0.5, 0.5,-0.5),
        float3(-0.5, 0.5, 0.5), float3( 0.5, 0.5, 0.5), float3( 0.5, 0.5,-0.5),
        float3(-0.5, 0.5, 0.5), float3( 0.5, 0.5,-0.5), float3(-0.5, 0.5,-0.5),
        float3(-0.5,-0.5,-0.5), float3( 0.5,-0.5,-0.5), float3( 0.5,-0.5, 0.5),
        float3(-0.5,-0.5,-0.5), float3( 0.5,-0.5, 0.5), float3(-0.5,-0.5, 0.5)
    };
    static const float3 kCubeNorm[6] =
    {
        float3( 0, 0, 1), float3( 0, 0,-1),
        float3( 1, 0, 0), float3(-1, 0, 0),
        float3( 0, 1, 0), float3( 0,-1, 0)
    };

    float3 localP = kCubePos[vertexId % 36u];
    float3 localN = kCubeNorm[(vertexId % 36u) / 6u];
    float time = g_CameraPosTime.w;
    float glow = g_ColorB.a;

    VSOutput o;
    if (g_ColorC.a > 0.5f)
    {
        // Multi-shell crystal core (instance 0 = main core cube, instance 1 = counter-rotated diamond cage)
        float spin = g_CoreParams.w;
        float coreScale = g_ColorA.a * ((instanceId == 0u) ? 1.0f : 0.86f) * (0.95f + 0.05f * sin(time * 4.8f));
        float3x3 rotA = mul(
            RotAxis(normalize(float3(0.35f, 1.0f, 0.25f)), time * spin * ((instanceId == 0u) ? 1.0f : -1.35f)),
            RotAxis(normalize(float3(1.0f, 0.2f, 0.6f)), time * spin * 0.62f + float(instanceId) * 0.7854f));
        float3 wp = g_CoreParams.xyz + mul(rotA, localP * coreScale);
        o.PositionCS = mul(g_ViewProj, float4(wp, 1.0f));
        o.WorldPos = wp;
        o.NormalWS = normalize(mul(rotA, localN));
        o.PrimaryCol = float4(g_ColorA.rgb * glow, 1.0f);
        o.AccentCol = g_ColorB.rgb * glow * 1.25f;
        o.RimCol = g_ColorC.rgb * glow * 1.45f;
        o.IsCore = 1.0f;
        return o;
    }

    // Instanced 3D crystal cube from StructuredBuffer<float4>
    float4 pt = g_Points[instanceId];
    float fi = float(instanceId);
    float r0 = Hash11(fi * 1.37f);
    float r1 = Hash11(fi * 3.13f + 7.0f);
    float r2 = Hash11(fi * 5.71f + 19.0f);
    float r3 = Hash11(fi * 8.23f + 31.0f);

    float3 tumbleAxis = normalize(float3(r0 - 0.5f, r1 - 0.5f, r2 - 0.5f) + 0.02f);
    float3x3 cubeRot = RotAxis(tumbleAxis, time * (1.5f + r3 * 2.8f) + r0 * 6.28318f);
    float scale = g_ColorA.a * pt.w * (0.72f + r3 * 0.56f);

    float3 wp = pt.xyz + mul(cubeRot, localP * scale);
    o.PositionCS = mul(g_ViewProj, float4(wp, 1.0f));
    o.WorldPos = wp;
    o.NormalWS = normalize(mul(cubeRot, localN));

    float wave = 0.5f + 0.5f * sin(time * 3.8f + fi * 0.43f);
    float3 baseTint = lerp(g_ColorA.rgb, g_ColorB.rgb, saturate(r1 * 0.65f + wave * 0.35f));
    float3 accentTint = lerp(g_ColorB.rgb, g_ColorC.rgb, saturate(0.35f + wave * 0.65f));
    float sparkle = 0.85f + 0.25f * sin(time * 5.2f + fi * 1.9f);

    o.PrimaryCol = float4(baseTint * glow * sparkle, saturate(pt.w));
    o.AccentCol = accentTint * glow * 1.22f * sparkle;
    o.RimCol = g_ColorC.rgb * glow * 1.35f;
    o.IsCore = 0.0f;
    return o;
}
