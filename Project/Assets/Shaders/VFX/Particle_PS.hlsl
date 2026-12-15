// 3D Particle Pixel Shader with Multi-Shape Procedural SDF VFX (Shader Model 6.0 / DXC)
// ShapeId (ShapeExt.x):
//   0 = SoftOrb     (radial glow + procedural dissolve)
//   1 = SlashFlare  (tapered razor slash cut with plasma aura + white-hot spine)
//   2 = ShockRing   (expanding circular shockwave ring with angular energy ripple)
//   3 = SparkStreak (velocity-aligned needle spark with bright head & tapered tail)
//   4 = CrossStar   (sharp 4+4 point anisotropic impact flash)
cbuffer ParticleCB : register(b0)
{
    float4x4 g_ViewProj;
    float4   g_CameraRight;
    float4   g_CameraUp;
    float4   g_DepthParams; // x: nearZ, y: farZ, z: screenW, w: screenH
};

Texture2D<float> g_SceneDepth : register(t0);

struct PSInput
{
    float4 PositionCS       : SV_POSITION;
    float2 UV               : TEXCOORD0;
    float4 Color            : COLOR0;
    float  NormalizedAge    : TEXCOORD1;
    float  DissolveStrength : TEXCOORD2;
    float4 ShapeExt         : TEXCOORD3;
};

float LinearizeDepth(float ndcZ)
{
    float n = max(0.01f, g_DepthParams.x);
    float f = max(n + 1.0f, g_DepthParams.y);
    return (n * f) / max(1e-4f, f - ndcZ * (f - n));
}

float ComputeSoftParticleFade(float4 posCS, float softRangeMeters)
{
    int2 maxCoord = max(int2(0, 0), int2(g_DepthParams.zw) - int2(1, 1));
    int2 pix = clamp(int2(posCS.xy), int2(0, 0), maxCoord);
    float sceneNdcZ = g_SceneDepth.Load(int3(pix, 0));
    float sceneLinZ = LinearizeDepth(sceneNdcZ);
    float partLinZ = LinearizeDepth(posCS.z);
    float diff = sceneLinZ - partLinZ;
    if (diff <= 0.0f)
    {
        return 0.0f;
    }
    return saturate(diff / max(0.05f, softRangeMeters));
}

float Hash21(float2 p)
{
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

float ValueNoise(float2 uv)
{
    float2 i = floor(uv);
    float2 f = frac(uv);
    f = f * f * (3.0f - 2.0f * f);

    float a = Hash21(i);
    float b = Hash21(i + float2(1.0f, 0.0f));
    float c = Hash21(i + float2(0.0f, 1.0f));
    float d = Hash21(i + float2(1.0f, 1.0f));

    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float2 p = input.UV * 2.0f - 1.0f;
    int shapeId = (int)round(input.ShapeExt.x);

    // Hardware-exact depth occlusion + soft intersection fade against opaque scene geometry
    float softRange = (shapeId == 0 || shapeId == 2) ? 0.55f : 0.16f;
    float softFade = ComputeSoftParticleFade(input.PositionCS, softRange);
    if (softFade < 0.005f)
    {
        discard;
    }

    // -------------------------------------------------------------------------
    // 1. SlashFlare: Razor-sharp energy blade cut (crescent/lens slash)
    // -------------------------------------------------------------------------
    if (shapeId == 1)
    {
        float ax = abs(p.x);
        if (ax >= 1.0f)
        {
            discard;
        }
        float curveAmt = input.ShapeExt.z; // subtle crescent curvature (-1..1)
        float ay = abs(p.y - (p.x * p.x - 0.35f) * 0.24f * curveAmt);

        // Tapered diamond/lens blade envelope
        float env = pow(saturate(1.0f - ax), 1.25f);
        float normY = ay / max(0.025f, env * 0.58f);

        float edgeFade = smoothstep(1.0f, 0.72f, ax);
        float aura = exp(-normY * normY * 3.4f) * edgeFade;
        float spine = exp(-normY * normY * 22.0f) * smoothstep(0.98f, 0.30f, ax);

        float n = ValueNoise(float2(input.UV.x * 11.0f - input.NormalizedAge * 5.0f, input.UV.y * 4.5f));
        float dissolve = smoothstep(input.NormalizedAge * input.DissolveStrength - 0.20f,
                                    input.NormalizedAge * input.DissolveStrength + 0.22f,
                                    n * 0.55f + spine * 0.70f + aura * 0.35f);

        float alpha = saturate(input.Color.a * (aura * (0.76f + 0.32f * n) + spine * 0.85f) * dissolve) * softFade;
        if (alpha < 0.01f)
        {
            discard;
        }
        float3 hotColor = lerp(input.Color.rgb, float3(1.55f, 1.50f, 1.48f), saturate(spine * 0.78f));
        return float4(hotColor, alpha);
    }

    // -------------------------------------------------------------------------
    // 2. ShockRing: Crisp expanding impact shockwave ring
    // -------------------------------------------------------------------------
    if (shapeId == 2)
    {
        float dist = length(p);
        if (dist > 1.0f)
        {
            discard;
        }

        float ringRadius = 0.78f;
        float baseThick = max(0.035f, input.ShapeExt.z);
        float thickness = baseThick * lerp(1.15f, 0.38f, input.NormalizedAge);
        float dRing = abs(dist - ringRadius) / max(0.02f, thickness);

        float ang = atan2(p.y, p.x);
        float ripple = 0.76f + 0.30f * ValueNoise(float2(ang * 3.2f, input.NormalizedAge * 4.0f + dist * 3.5f));

        float ring = exp(-dRing * dRing * 2.6f);
        float innerWake = smoothstep(ringRadius - thickness * 3.0f, ringRadius, dist) * step(dist, ringRadius) * 0.26f;
        float edgeMask = smoothstep(1.0f, 0.88f, dist);
        float core = exp(-dRing * dRing * 14.0f);

        float alpha = saturate(input.Color.a * (ring * ripple + innerWake) * edgeMask) * softFade;
        if (alpha < 0.01f)
        {
            discard;
        }
        float3 hotColor = lerp(input.Color.rgb, float3(1.55f, 1.52f, 1.50f), saturate(core * 0.65f));
        return float4(hotColor, alpha);
    }

    // -------------------------------------------------------------------------
    // 3. SparkStreak: Velocity-stretched razor spark needle
    // -------------------------------------------------------------------------
    if (shapeId == 3)
    {
        float headFade = smoothstep(1.0f, 0.42f, p.x);
        float tailFade = smoothstep(-1.0f, 0.35f, p.x);
        float widthEnv = lerp(0.16f, 0.56f, saturate((p.x + 1.0f) * 0.5f)) * headFade;
        float normY = abs(p.y) / max(0.025f, widthEnv);

        float streak = exp(-normY * normY * 3.2f) * headFade * tailFade;
        float core = exp(-normY * normY * 18.0f) * smoothstep(-0.35f, 0.65f, p.x) * headFade;

        float alpha = saturate(input.Color.a * (streak * 0.92f + core * 0.55f)) * softFade;
        if (alpha < 0.01f)
        {
            discard;
        }
        float3 hotColor = lerp(input.Color.rgb, float3(1.65f, 1.58f, 1.48f), saturate(core * 0.78f));
        return float4(hotColor, alpha);
    }

    // -------------------------------------------------------------------------
    // 4. CrossStar: Crisp 4+4 point anisotropic hit impact flash
    // -------------------------------------------------------------------------
    if (shapeId == 4)
    {
        float dist = length(p);
        if (dist > 1.0f)
        {
            discard;
        }

        float2 ap = abs(p);
        float sharp = max(6.5f, input.ShapeExt.z);

        float hSpike = exp(-ap.y * sharp) * pow(saturate(1.0f - ap.x), 1.35f);
        float vSpike = exp(-ap.x * sharp) * pow(saturate(1.0f - ap.y), 1.35f);

        float2 d = float2(abs(p.x + p.y), abs(p.x - p.y)) * 0.70710678f;
        float diag = (exp(-d.y * sharp * 1.45f) * pow(saturate(1.0f - d.x * 1.55f), 1.5f)
                    + exp(-d.x * sharp * 1.45f) * pow(saturate(1.0f - d.y * 1.55f), 1.5f)) * 0.45f;

        float centerCore = exp(-dist * dist * 16.0f);
        float edgeMask = smoothstep(1.0f, 0.82f, dist);

        float shape = saturate(hSpike + vSpike + diag + centerCore * 1.15f) * edgeMask;
        float alpha = saturate(input.Color.a * shape) * softFade;
        if (alpha < 0.01f)
        {
            discard;
        }
        float3 hotColor = lerp(input.Color.rgb, float3(1.65f, 1.62f, 1.58f), saturate(centerCore * 0.82f + (hSpike + vSpike) * 0.35f));
        return float4(hotColor, alpha);
    }

    // -------------------------------------------------------------------------
    // 0. SoftOrb (Default): Soft glowing circular core + procedural dissolve
    // -------------------------------------------------------------------------
    float dist = length(p);
    if (dist > 1.0f)
    {
        discard;
    }

    float core = saturate(1.0f - dist);
    float shapeMask = pow(core, 1.65f);

    float noise = ValueNoise(input.UV * 5.0f + float2(input.NormalizedAge * 2.0f, -input.NormalizedAge * 1.5f));
    float threshold = input.NormalizedAge * input.DissolveStrength;
    float dissolveMask = smoothstep(threshold - 0.15f, threshold + 0.15f, noise + core * 0.45f);

    float alpha = input.Color.a * shapeMask * dissolveMask * softFade;
    if (alpha < 0.01f)
    {
        discard;
    }

    float3 hotColor = input.Color.rgb * (0.90f + pow(core, 2.5f) * 0.45f);
    return float4(hotColor, alpha);
}
