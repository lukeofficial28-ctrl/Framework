//=============================================================================
// VFX/VoxelVortex.vs.hlsl
// GPU-Instanced 3D Cube Vortex + Central Luminous Core (MISSION CLEAR, SM 6.0)
// 1 Draw Call: Instance 0 = Glowing Central Core, Instances 1..768 = Swirling Voxel Cubes
//=============================================================================

cbuffer VoxelVortexCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_CenterTime;   // xyz: world center, w: timeSec
    float4   g_CoreColor;    // rgb: deep rank core color, a: expandProgress (0..1)
    float4   g_MidColor;     // rgb: vivid mid-band rank gradient color, a: unused
    float4   g_OuterColor;   // rgb: luminous outer rim rank tint, a: opacity
    float4   g_VortexParams; // x: baseRadius, y: cubeSize, z: spinSpeed, w: glowIntensity
};

struct VSOutput
{
    float4 PositionCS : SV_POSITION;
    float3 NormalWS   : NORMAL0;
    float4 CubeColor  : COLOR0;
    float3 AccentColor: TEXCOORD1;
    float  IsCore     : TEXCOORD0;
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
    // Procedural 36-vertex unit cube [-0.5, +0.5]
    static const float3 kCubePos[36] =
    {
        // +Z
        float3(-0.5,-0.5, 0.5), float3( 0.5,-0.5, 0.5), float3( 0.5, 0.5, 0.5),
        float3(-0.5,-0.5, 0.5), float3( 0.5, 0.5, 0.5), float3(-0.5, 0.5, 0.5),
        // -Z
        float3( 0.5,-0.5,-0.5), float3(-0.5,-0.5,-0.5), float3(-0.5, 0.5,-0.5),
        float3( 0.5,-0.5,-0.5), float3(-0.5, 0.5,-0.5), float3( 0.5, 0.5,-0.5),
        // +X
        float3( 0.5,-0.5, 0.5), float3( 0.5,-0.5,-0.5), float3( 0.5, 0.5,-0.5),
        float3( 0.5,-0.5, 0.5), float3( 0.5, 0.5,-0.5), float3( 0.5, 0.5, 0.5),
        // -X
        float3(-0.5,-0.5,-0.5), float3(-0.5,-0.5, 0.5), float3(-0.5, 0.5, 0.5),
        float3(-0.5,-0.5,-0.5), float3(-0.5, 0.5, 0.5), float3(-0.5, 0.5,-0.5),
        // +Y
        float3(-0.5, 0.5, 0.5), float3( 0.5, 0.5, 0.5), float3( 0.5, 0.5,-0.5),
        float3(-0.5, 0.5, 0.5), float3( 0.5, 0.5,-0.5), float3(-0.5, 0.5,-0.5),
        // -Y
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

    float time = g_CenterTime.w;
    float expand = saturate(g_CoreColor.a);
    float easeExpand = 1.0f - pow(1.0f - expand, 3.0f);
    float opacity = saturate(g_OuterColor.a);

    VSOutput o;
    if (instanceId == 0u)
    {
        // Central luminous faceted jewel core (rich CoreColor -> MidColor rim, never blown-out flat white!)
        float coreScale = g_VortexParams.x * 0.28f * easeExpand * (0.94f + 0.06f * sin(time * 4.5f));
        float3x3 rot = mul(RotAxis(normalize(float3(0.4f, 1.0f, 0.2f)), time * 1.4f),
                           RotAxis(normalize(float3(1.0f, 0.0f, 0.5f)), time * 1.0f));
        float3 wp = g_CenterTime.xyz + mul(rot, localP * coreScale);
        o.PositionCS = mul(g_ViewProj, float4(wp, 1.0f));
        o.NormalWS = normalize(mul(rot, localN));
        o.CubeColor = float4(g_CoreColor.rgb * g_VortexParams.w * 1.25f, opacity);
        o.AccentColor = g_MidColor.rgb * g_VortexParams.w * 1.35f;
        o.IsCore = 1.0f;
        return o;
    }

    // 768 delicate glowing cubes arranged in concentric vivid-cyan inner shell + interlocking white atomic rings
    float fi = float(instanceId);
    float r0 = Hash11(fi * 1.13f);
    float r1 = Hash11(fi * 2.71f + 13.0f);
    float r2 = Hash11(fi * 4.37f + 29.0f);
    float r3 = Hash11(fi * 7.19f + 47.0f);

    int ringBand = (int)(instanceId % 5u); // 0,1 = tight vivid cyan inner rings, 2,3 = crisp white orbital rings, 4 = outer ring + starry halo
    float baseAngle = r0 * 6.2831853f;
    float spinDir = (ringBand % 2 == 0) ? 1.0f : -1.0f;
    float orbitSpeed = g_VortexParams.z * (0.60f + (1.0f - r1 * 0.45f) * 0.70f) * spinDir;
    float angle = baseAngle + time * orbitSpeed;

    float ringRadius = g_VortexParams.x * (
        (ringBand == 0) ? (0.36f + r1 * 0.20f) :
        (ringBand == 1) ? (0.54f + r1 * 0.20f) :
        (ringBand == 2) ? (0.86f + r1 * 0.22f) :
        (ringBand == 3) ? (1.02f + r1 * 0.24f) :
                          (1.18f + r1 * 0.44f));
    ringRadius *= easeExpand;

    float thickY = (r2 - 0.5f) * g_VortexParams.x * ((ringBand == 4) ? 0.52f : 0.20f) * easeExpand;
    float3 orbitPos = float3(cos(angle) * ringRadius, thickY, sin(angle) * ringRadius);

    // Interlocking tilted atomic/galaxy orbital planes
    float3 tiltAxis = (ringBand == 0) ? normalize(float3(0.35f, 0.0f, 1.0f)) :
                      (ringBand == 1) ? normalize(float3(1.0f, 0.0f, -0.45f)) :
                      (ringBand == 2) ? normalize(float3(-0.62f, 0.0f, 0.78f)) :
                      (ringBand == 3) ? normalize(float3(0.75f, 0.0f, 0.66f)) :
                                        normalize(float3(0.20f, 0.0f, 0.98f));
    float tiltAngle = (ringBand == 0) ?  0.48f :
                      (ringBand == 1) ? -0.62f :
                      (ringBand == 2) ?  0.86f :
                      (ringBand == 3) ? -0.78f : 0.22f;
    float3x3 ringTilt = RotAxis(tiltAxis, tiltAngle + sin(time * 0.45f + float(ringBand)) * 0.10f);
    orbitPos = mul(ringTilt, orbitPos);

    // Delicate tumbling cubes (uniform crisp starry look, never oversized foreground blocks)
    float3 tumbleAxis = normalize(float3(r0 - 0.5f, r1 - 0.5f, r2 - 0.5f) + 0.01f);
    float3x3 cubeRot = RotAxis(tumbleAxis, time * (1.2f + r3 * 2.6f) + r0 * 6.28f);
    float cubeScale = g_VortexParams.y * (0.62f + r3 * 0.52f) * easeExpand;

    float3 wp = g_CenterTime.xyz + orbitPos + mul(cubeRot, localP * cubeScale);
    o.PositionCS = mul(g_ViewProj, float4(wp, 1.0f));
    o.NormalWS = normalize(mul(cubeRot, localN));

    // Strong, unmistakable 3-stop multi-hue Rank Gradient mapped cleanly across orbital bands + flowing spiral wave!
    float bandT = (ringBand == 0) ? (0.06f + r1 * 0.16f) :
                  (ringBand == 1) ? (0.28f + r1 * 0.20f) :
                  (ringBand == 2) ? (0.50f + r1 * 0.22f) :
                  (ringBand == 3) ? (0.72f + r1 * 0.18f) :
                                    (0.84f + r1 * 0.16f);
    float spiralWave = 0.5f + 0.5f * sin(angle * 2.0f - time * 2.1f + r0 * 3.14f);
    float gradT = saturate(bandT + (spiralWave - 0.5f) * 0.26f);

    float3 baseTint = (gradT < 0.5f)
        ? lerp(g_CoreColor.rgb, g_MidColor.rgb, gradT * 2.0f)
        : lerp(g_MidColor.rgb, g_OuterColor.rgb, (gradT - 0.5f) * 2.0f);
    float3 accentTint = (gradT < 0.5f)
        ? lerp(g_MidColor.rgb, g_OuterColor.rgb, gradT * 1.2f)
        : lerp(g_OuterColor.rgb, float3(1.0f, 1.0f, 1.0f), 0.22f);

    float sparkle = 0.86f + 0.24f * sin(time * 4.2f + fi * 1.7f);
    float energyScale = g_VortexParams.w * lerp(1.12f, 0.92f, gradT) * sparkle;
    o.CubeColor = float4(baseTint * energyScale, opacity);
    o.AccentColor = accentTint * (energyScale * 1.18f);
    o.IsCore = (ringBand <= 1) ? 0.45f : 0.0f;
    return o;
}
