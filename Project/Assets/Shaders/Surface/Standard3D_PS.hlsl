// Standard 3D HDR Pixel Shader with 3x3 PCF Soft Shadows & BaseColor Texture (SM 6.0)
cbuffer PerFrameCB : register(b0)
{
    float4x4 g_ViewProj;
    float4x4 g_LightViewProj;
    float4   g_CameraPos;
    float4   g_LightDirection;
    float4   g_LightColor;
    float4   g_AmbientSkyColor;
    float4   g_AmbientGroundColor;
    float4   g_ShadowParams; // x: texelSize, y: depthBias, z: shadowStrength, w: enabled
    float4   g_PointLightMeta;              // x: pointLightCount (0..8)
    float4   g_PointLightPosRadius[8];      // xyz: world pos, w: radius
    float4   g_PointLightColorIntensity[8]; // rgb: color, w: intensity
};

cbuffer PerObjectCB : register(b1)
{
    float4x4 g_World;
    float4x4 g_WorldInvTranspose;
    float4   g_BaseColor;
    float4   g_MaterialParams; // x: metallic, y: roughness, z: hasSkinning, w: hasBaseColorTex
    float4   g_EmissiveColor;    // rgb: uniform hit-flash, w: hasEmissiveTex
    float4   g_EmissiveTint;     // rgb: emissive map tint, w: emissive map intensity
    float4   g_WeatheringParams; // x: strength (0..1), y: slabSize, z: puddleStrength, w: crackStrength
};

Texture2D<float>  g_ShadowMap    : register(t0);
Texture2D<float4> g_BaseColorTex : register(t1);
Texture2D<float4> g_EmissiveTex  : register(t2);

SamplerComparisonState g_ShadowSampler : register(s0);
SamplerState           g_LinearSampler : register(s1);

struct PSInput
{
    float4 PositionCS  : SV_POSITION;
    float3 PositionWS  : POSITION0;
    float3 NormalWS    : NORMAL0;
    float2 TexCoord    : TEXCOORD0;
    float4 VertexColor : COLOR0;
    float4 ShadowPosLS : TEXCOORD1;
};

float SampleShadowPCF3x3(float4 shadowPosLS, float NdotL)
{
    if (g_ShadowParams.w < 0.5f)
    {
        return 1.0f;
    }

    float3 projCoords = shadowPosLS.xyz / max(shadowPosLS.w, 1e-5f);
    float2 shadowUV = float2(projCoords.x * 0.5f + 0.5f, -projCoords.y * 0.5f + 0.5f);
    float currentDepth = projCoords.z;

    if (shadowUV.x < 0.0f || shadowUV.x > 1.0f ||
        shadowUV.y < 0.0f || shadowUV.y > 1.0f ||
        currentDepth < 0.0f || currentDepth > 1.0f)
    {
        return 1.0f;
    }

    float slopeBias = g_ShadowParams.y * (1.0f + (1.0f - saturate(NdotL)) * 2.5f);
    float compareDepth = currentDepth - slopeBias;
    float texel = g_ShadowParams.x;

    float lit = 0.0f;
    [unroll]
    for (int y = -1; y <= 1; ++y)
    {
        [unroll]
        for (int x = -1; x <= 1; ++x)
        {
            lit += g_ShadowMap.SampleCmpLevelZero(
                g_ShadowSampler,
                shadowUV + float2(x, y) * texel,
                compareDepth);
        }
    }
    lit /= 9.0f;
    // Smooth border fade near shadow frustum edges so shadows never hard-pop at 17m
    float2 edgeDist = min(shadowUV, 1.0f - shadowUV);
    float edgeFade = smoothstep(0.0f, 0.12f, min(edgeDist.x, edgeDist.y));
    float finalLit = lerp(1.0f, lit, edgeFade);
    return lerp(1.0f - g_ShadowParams.z, 1.0f, finalLit);
}

//-----------------------------------------------------------------------------
// World-Space Procedural Concrete Grime, Cracks, Slab Seams & Oil Puddles
//-----------------------------------------------------------------------------
float WeatherHash21(float2 p)
{
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

float WeatherNoise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    float2 u = f * f * (3.0f - 2.0f * f);
    float a = WeatherHash21(i);
    float b = WeatherHash21(i + float2(1.0f, 0.0f));
    float c = WeatherHash21(i + float2(0.0f, 1.0f));
    float d = WeatherHash21(i + float2(1.0f, 1.0f));
    return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
}

float WeatherFbm(float2 p)
{
    float v = 0.0f;
    float amp = 0.5f;
    float2x2 rot = float2x2(0.80f, -0.60f, 0.60f, 0.80f);
    [unroll]
    for (int i = 0; i < 4; ++i)
    {
        v += amp * WeatherNoise(p);
        p = mul(rot, p) * 2.04f + float2(13.7f, 7.3f);
        amp *= 0.5f;
    }
    return v;
}

float WeatherCrackPattern(float2 p)
{
    // Domain-warped ridged FBM for organic branching concrete cracks
    float2 warp = float2(
        WeatherNoise(p * 0.65f + float2(4.1f, 9.2f)),
        WeatherNoise(p * 0.65f + float2(17.3f, 2.8f))) - 0.5f;
    float2 q = p + warp * 1.15f;
    float r1 = 1.0f - abs(WeatherNoise(q * 1.05f) * 2.0f - 1.0f);
    float r2 = 1.0f - abs(WeatherNoise(q * 2.35f + float2(8.4f, 3.1f)) * 2.0f - 1.0f);
    float c1 = pow(saturate(r1), 16.0f);
    float c2 = pow(saturate(r2), 18.0f) * 0.65f;
    return saturate(c1 + c2);
}

float WeatherSurfaceHeight(float2 p, float slabSize, float isHorizontal)
{
    float grain = WeatherNoise(p * 7.5f) * 0.45f + WeatherNoise(p * 21.0f) * 0.30f;
    float cracks = WeatherCrackPattern(p * 0.52f);
    float seam = 0.0f;
    if (isHorizontal > 0.5f)
    {
        float2 cell = frac(p / max(slabSize, 0.5f));
        float distEdge = min(min(cell.x, 1.0f - cell.x), min(cell.y, 1.0f - cell.y));
        float edgeNoise = (WeatherNoise(p * 3.8f) - 0.5f) * 0.008f;
        seam = 1.0f - smoothstep(0.004f, 0.020f, distEdge + edgeNoise);
    }
    return grain * 0.14f - cracks * 0.55f - seam * 0.48f;
}

float4 PSMain(PSInput input) : SV_TARGET
{
    float3 N = normalize(input.NormalWS);
    float3 V = normalize(g_CameraPos.xyz - input.PositionWS);
    float3 L = normalize(-g_LightDirection.xyz);

    float4 texSample = (g_MaterialParams.w > 0.5f)
        ? g_BaseColorTex.Sample(g_LinearSampler, input.TexCoord)
        : float4(1.0f, 1.0f, 1.0f, 1.0f);

    float3 albedo = g_BaseColor.rgb * input.VertexColor.rgb * texSample.rgb;
    float metallic = saturate(g_MaterialParams.x);
    float roughness = clamp(g_MaterialParams.y, 0.05f, 1.0f);
    float lightIntensity = g_LightDirection.w;

    // World-space concrete grime, cracks, slab seams, oil puddles & bump normal relief
    float weatherStrength = saturate(g_WeatheringParams.x);
    if (weatherStrength > 0.01f)
    {
        float isHorizontal = smoothstep(0.55f, 0.85f, abs(N.y));
        float2 wp = (isHorizontal > 0.5f)
            ? input.PositionWS.xz
            : ((abs(N.x) > abs(N.z)) ? input.PositionWS.zy : input.PositionWS.xy);
        float slabSize = max(g_WeatheringParams.y, 1.0f);

        // 1. Concrete expansion slab grid + subtle per-slab brightness/tint shift
        float2 slabId = floor(wp / slabSize);
        float slabTone = (WeatherHash21(slabId) - 0.5f) * 0.16f * isHorizontal;
        float2 slabUV = frac(wp / slabSize);
        float edgeDist = min(min(slabUV.x, 1.0f - slabUV.x), min(slabUV.y, 1.0f - slabUV.y));
        float seamJitter = (WeatherNoise(wp * 4.2f) - 0.5f) * 0.007f;
        float seamMask = (1.0f - smoothstep(0.003f, 0.017f, edgeDist + seamJitter)) * isHorizontal;
        float edgeWear = (1.0f - smoothstep(0.012f, 0.065f, edgeDist)) * WeatherNoise(wp * 2.6f) * isHorizontal;

        // 2. Macro battle scorch/soot grime + mid rust-dirt blotches + fine concrete aggregate grit
        float macroGrime = WeatherFbm(wp * 0.16f + float2(3.2f, 11.4f));
        float midGrime   = WeatherFbm(wp * 0.58f + float2(19.1f, 5.7f));
        float fineGrit   = WeatherNoise(wp * 6.5f) * 0.6f + WeatherNoise(wp * 19.5f) * 0.4f;

        float scorchMask = smoothstep(0.42f, 0.78f, macroGrime) * 0.65f + smoothstep(0.52f, 0.82f, midGrime) * 0.45f;
        scorchMask = saturate(scorchMask);

        float rustTintMask = smoothstep(0.56f, 0.84f, WeatherFbm(wp * 0.34f + float2(27.5f, 14.2f))) * 0.55f;

        // 3. Organic concrete fracture cracks
        float cracks = WeatherCrackPattern(wp * 0.52f) * saturate(g_WeatheringParams.w);

        // 4. Damp dark oil / rain puddle patches (horizontal floors only, soft organic transition)
        float puddleNoise = WeatherFbm(wp * 0.24f + float2(41.3f, 8.9f));
        float puddleMask = smoothstep(0.56f, 0.78f, puddleNoise) * isHorizontal * saturate(g_WeatheringParams.z);

        // Combine grime, rust, soot, cracks & slab wear into albedo
        float3 dirtyAlbedo = albedo * (1.0f + slabTone);
        // Fine aggregate variation breaks up flat blurry concrete texture
        dirtyAlbedo *= lerp(0.80f, 1.14f, fineGrit);
        // Warm rust / dried mud accumulation
        dirtyAlbedo = lerp(dirtyAlbedo, dirtyAlbedo * float3(0.66f, 0.50f, 0.38f), rustTintMask);
        // Deep charcoal soot / oil grime & tire/combat scuffing
        dirtyAlbedo = lerp(dirtyAlbedo, dirtyAlbedo * float3(0.38f, 0.37f, 0.39f), scorchMask * 0.78f);
        // Lighter dusty concrete wear along slab edges
        dirtyAlbedo = lerp(dirtyAlbedo, dirtyAlbedo * 1.18f + float3(0.03f, 0.03f, 0.025f), edgeWear * 0.45f);
        // Dark crisp slab seams and fracture cracks
        float darkCrevice = saturate(seamMask * 0.78f + cracks * 0.85f);
        dirtyAlbedo *= (1.0f - darkCrevice * 0.72f);
        // Damp oil / puddle darkening
        dirtyAlbedo *= lerp(1.0f, 0.54f, puddleMask);

        albedo = lerp(albedo, dirtyAlbedo, weatherStrength);

        // Roughness contrast: dusty rough concrete (0.88) vs glossy dark oil/puddles (0.16)
        float dirtyRoughness = saturate(0.76f + (1.0f - fineGrit) * 0.18f + edgeWear * 0.08f - scorchMask * 0.10f);
        dirtyRoughness = lerp(dirtyRoughness, 0.16f, puddleMask);
        roughness = lerp(roughness, dirtyRoughness, weatherStrength);
        metallic = lerp(metallic, max(metallic, 0.22f * puddleMask), weatherStrength);

        // 5. Ultra-lightweight normal relief reusing already-computed grit/cracks/seams (0 extra noise evals!)
        float hC = fineGrit * 0.14f - cracks * 0.28f - seamMask * 0.30f;
        float bumpScale = weatherStrength * (1.0f - puddleMask * 0.88f);
        float3 dPosX = ddx(input.PositionWS);
        float3 dPosY = ddy(input.PositionWS);
        float dhX = ddx(hC);
        float dhY = ddy(hC);
        float3 r1 = cross(dPosY, N);
        float3 r2 = cross(N, dPosX);
        float det = dot(dPosX, r1);
        float3 surfGrad = sign(det) * (dhX * r1 + dhY * r2);
        float safeDet = max(abs(det), 1e-3f);
        float3 bumpDelta = clamp((surfGrad / safeDet) * (bumpScale * 0.025f), -0.18f, 0.18f);
        N = normalize(N - bumpDelta);
    }

    //-------------------------------------------------------------------------
    // Cook-Torrance GGX PBR + Analytical Procedural IBL
    //-------------------------------------------------------------------------
    const float kPi = 3.14159265f;
    float NdotV = max(dot(N, V), 0.001f);
    float a = roughness * roughness;
    float a2 = max(a * a, 0.0004f);
    float kGeom = ((roughness + 1.0f) * (roughness + 1.0f)) * 0.125f;
    float Gv = NdotV / (NdotV * (1.0f - kGeom) + kGeom);
    float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), albedo, metallic);
    float3 kD_base = (1.0f - metallic) * albedo;

    float3 H = normalize(L + V);
    float NdotL = saturate(dot(N, L));
    float NdotH = saturate(dot(N, H));
    float HdotV = saturate(dot(H, V));
    float shadowFactor = SampleShadowPCF3x3(input.ShadowPosLS, NdotL);

    float denomD = (NdotH * NdotH * (a2 - 1.0f) + 1.0f);
    float D = a2 / max(kPi * denomD * denomD, 1e-5f);
    float Gl = NdotL / (NdotL * (1.0f - kGeom) + kGeom);
    float3 F = F0 + (1.0f - F0) * pow(1.0f - HdotV, 5.0f);
    float3 directSpecular = (D * Gv * Gl * F) / max(4.0f * NdotV * NdotL, 0.001f);
    float3 directDiffuse = (1.0f - F) * kD_base * (1.0f / kPi);
    float3 directRadiance = g_LightColor.rgb * (NdotL * lightIntensity * shadowFactor);
    float3 directLighting = (directDiffuse * 2.6f + directSpecular) * directRadiance;

    // Point Lights (up to 8 stage lights with GGX specular & smooth range falloff)
    float3 pointLighting = float3(0.0f, 0.0f, 0.0f);
    int ptCount = clamp((int)g_PointLightMeta.x, 0, 8);
    [loop]
    for (int pi = 0; pi < ptCount; ++pi)
    {
        float3 toLight = g_PointLightPosRadius[pi].xyz - input.PositionWS;
        float radius = max(g_PointLightPosRadius[pi].w, 0.1f);
        float distSq = dot(toLight, toLight);
        float dist = sqrt(max(distSq, 1e-5f));
        if (dist < radius)
        {
            float3 Lp = toLight / dist;
            float normD = saturate(dist / radius);
            float atten = (1.0f - normD * normD);
            atten *= atten;
            float NdotLp = saturate(dot(N, Lp));
            float3 Hp = normalize(Lp + V);
            float NdotHp = saturate(dot(N, Hp));
            float HdotVp = saturate(dot(Hp, V));
            float denomDp = (NdotHp * NdotHp * (a2 - 1.0f) + 1.0f);
            float Dp = a2 / max(kPi * denomDp * denomDp, 1e-5f);
            float Glp = NdotLp / (NdotLp * (1.0f - kGeom) + kGeom);
            float3 Fp = F0 + (1.0f - F0) * pow(1.0f - HdotVp, 5.0f);
            float3 specP = (Dp * Gv * Glp * Fp) / max(4.0f * NdotV * NdotLp, 0.001f);
            float3 diffP = (1.0f - Fp) * kD_base * (2.6f / kPi);
            float3 pCol = g_PointLightColorIntensity[pi].rgb * (g_PointLightColorIntensity[pi].w * atten * NdotLp);
            pointLighting += (diffP + specP) * pCol;
        }
    }

    // Hemisphere diffuse IBL + Analytical Procedural Specular IBL (makes wet puddles, armor & blades shine!)
    float hemiFactor = N.y * 0.5f + 0.5f;
    float3 ambientLight = lerp(g_AmbientGroundColor.rgb, g_AmbientSkyColor.rgb, hemiFactor);
    float3 F_ibl = F0 + (max(float3(1.0f - roughness, 1.0f - roughness, 1.0f - roughness), F0) - F0) * pow(1.0f - NdotV, 5.0f);
    float3 diffuseIBL = (1.0f - F_ibl) * kD_base * ambientLight;

    float3 R = reflect(-V, N);
    float rHoriz = exp(-abs(R.y) * lerp(9.0f, 2.2f, roughness));
    float rSky = smoothstep(-0.15f, 0.65f, R.y);
    float3 envSkyCol = lerp(g_AmbientGroundColor.rgb * 0.85f, g_AmbientSkyColor.rgb * 1.45f, rSky);
    float3 envHorizonGlow = lerp(float3(0.32f, 0.22f, 0.18f), float3(0.16f, 0.42f, 0.58f), saturate(R.z * 0.5f + 0.5f));
    float3 envReflect = envSkyCol + envHorizonGlow * (rHoriz * 0.65f);
    // Sun disc reflection highlight on glossy surfaces (blades / wet oil puddles)
    float sunSpec = pow(saturate(dot(R, L)), lerp(96.0f, 6.0f, roughness)) * (1.0f - roughness * 0.75f);
    envReflect += g_LightColor.rgb * (sunSpec * 0.45f * shadowFactor);
    float3 specularIBL = envReflect * F_ibl * lerp(0.95f, 0.18f, roughness * roughness);

    // Character-focused backlit rim light (keeps combatants crisp against dark ruined environments)
    float isCharacter = step(0.5f, g_MaterialParams.z);
    float backLit = saturate(dot(-L, V) * 0.5f + 0.5f);
    float rimPow = lerp(3.4f, 2.5f, isCharacter);
    float rim = pow(1.0f - NdotV, rimPow);
    float3 rimColor = lerp(g_AmbientSkyColor.rgb * 0.14f, (g_AmbientSkyColor.rgb * 0.65f + g_LightColor.rgb * 0.45f * backLit) * 0.52f, isCharacter) * rim;
    float3 charLift = isCharacter * (albedo * g_AmbientSkyColor.rgb * 0.16f);

    // Emissive map (glTF emissiveTexture: sword blade, character eyes, enemy telegraph veins/core)
    float3 emissiveMap = float3(0.0f, 0.0f, 0.0f);
    if (g_EmissiveColor.w > 0.5f)
    {
        float3 emSample = g_EmissiveTex.Sample(g_LinearSampler, input.TexCoord).rgb;
        float emLuma = max(emSample.r, max(emSample.g, emSample.b));
        // Blend between natural map RGB (normal) and bright tinted glow (telegraph override)
        float3 baseGlow = emSample * g_EmissiveTint.rgb;
        float3 tintOverride = g_EmissiveTint.rgb * emLuma;
        float tintSat = max(g_EmissiveTint.r, max(g_EmissiveTint.g, g_EmissiveTint.b)) -
                        min(g_EmissiveTint.r, min(g_EmissiveTint.g, g_EmissiveTint.b));
        emissiveMap = lerp(baseGlow, tintOverride, saturate(tintSat)) * g_EmissiveTint.w;
    }

    // Output linear HDR radiance (tone-mapped & bloomed in PostProcess pass)
    float3 finalHDR = diffuseIBL + specularIBL + charLift + directLighting + pointLighting + rimColor + emissiveMap + g_EmissiveColor.rgb;

    // Height-aware Ruined-District Atmospheric Ash-Haze Fog (gives dramatic depth to distant shattered skyscrapers)
    float camDist = length(g_CameraPos.xyz - input.PositionWS);
    float distFog = 1.0f - exp(-max(0.0f, camDist - 22.0f) * 0.0095f);
    float heightAtten = saturate(exp(-max(0.0f, input.PositionWS.y + 4.0f) * 0.018f));
    float fogFactor = saturate(distFog * lerp(0.55f, 1.0f, heightAtten)) * 0.72f;
    // Smoky cyber-twilight ash haze with subtle burning-city warm lower horizon glow
    float lowHorizon = saturate(1.0f - (input.PositionWS.y + 10.0f) / 36.0f);
    float3 fogColor = lerp(float3(0.058f, 0.072f, 0.105f), float3(0.115f, 0.082f, 0.078f), lowHorizon * 0.55f);
    finalHDR = lerp(finalHDR, fogColor, fogFactor);

    return float4(finalHDR, g_BaseColor.a * input.VertexColor.a * texSample.a);
}
