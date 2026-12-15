#pragma once

#include "Application/Scripts/UI/GameHUD.h"
#include "Application/Scripts/UI/HUDTheme.h"

#include <imgui.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <unordered_map>

namespace Game::UI
{
    struct RGB
    {
        float r;
        float g;
        float b;
    };

    // Clean, high-contrast semantic color palette (distinct roles, zero visual mud)
    inline constexpr RGB kAstralWhite  = { 0.96f, 0.98f, 1.00f };
    inline constexpr RGB kAstralCyan   = { 0.24f, 0.88f, 1.00f };
    inline constexpr RGB kIceCyan      = { 0.68f, 0.96f, 1.00f };
    inline constexpr RGB kDeepAzure    = { 0.08f, 0.44f, 0.78f };
    inline constexpr RGB kVitalGreen   = { 0.22f, 0.92f, 0.66f };
    inline constexpr RGB kVitalTeal    = { 0.14f, 0.72f, 0.64f };
    inline constexpr RGB kBladeCrimson = { 0.94f, 0.16f, 0.28f };
    inline constexpr RGB kHotScarlet   = { 1.00f, 0.30f, 0.36f };
    inline constexpr RGB kDeepCrimson  = { 0.48f, 0.06f, 0.14f };
    inline constexpr RGB kAstralGold   = { 1.00f, 0.84f, 0.30f };
    inline constexpr RGB kWarmAmber    = { 1.00f, 0.58f, 0.18f };
    inline constexpr RGB kAstralViolet = { 0.68f, 0.44f, 1.00f };
    inline constexpr RGB kSystemTeal   = { 0.18f, 0.88f, 0.76f };
    inline constexpr RGB kSteelBlue    = { 0.46f, 0.68f, 0.98f };
    inline constexpr RGB kMutedSlate   = { 0.58f, 0.66f, 0.76f };
    inline constexpr RGB kObsidian     = { 0.04f, 0.06f, 0.10f };
    inline constexpr RGB kPlateDark    = { 0.06f, 0.09f, 0.14f };

    inline constexpr float kPi = 3.14159265f;
    inline constexpr float kTwoPi = 6.28318530f;

    struct TrailGauge
    {
        float trailRatio = 1.0f;
        float holdTimer = 0.0f;
        float lastRatio = 1.0f;
        float hitFlash = 0.0f;
        float lastSeenTime = 0.0f;
        bool initialized = false;

        void Update(float currentRatio, float dt, float nowSec, float holdSec = 0.26f, float catchupSpeed = 1.45f) noexcept;
    };

    struct HUDRuntimeAnimState
    {
        float lastCombatTime = -1.0f;
        float lastOverlayTime = -1.0f;

        TrailGauge playerHpTrail{};
        float playerUltSmooth = 0.0f;

        Engine::u32 lastCombo = 0;
        float comboPop = 0.0f;
        float comboSlash = 0.0f;

        std::unordered_map<std::uint64_t, TrailGauge> entityHpTrails;
        std::unordered_map<std::uint64_t, TrailGauge> entityShieldTrails;

        std::array<float, 6> titleHoverAnim{};
        std::array<float, 6> pauseHoverAnim{};
        std::array<float, 5> resultHoverAnim{};

        float ComputeCombatDt(float nowSec) noexcept;
        float ComputeOverlayDt(float nowSec) noexcept;
        void PruneStaleTrails(float nowSec);
    };

    struct HUDRect
    {
        ImVec2 Pos;
        ImVec2 Size;
    };

    void SetHUDFonts(const GameHUDFonts& fonts) noexcept;
    const GameHUDFonts& GetHUDFonts() noexcept;
    HUDRuntimeAnimState& GetHUDAnimState() noexcept;

    inline ImFont* GetDisplayFont() noexcept
    {
        const auto& fonts = GetHUDFonts();
        return fonts.Display ? fonts.Display : ImGui::GetFont();
    }

    inline ImFont* GetTelemetryFont() noexcept
    {
        const auto& fonts = GetHUDFonts();
        return fonts.Telemetry ? fonts.Telemetry : ImGui::GetFont();
    }

    inline ImFont* GetBodyFont() noexcept
    {
        const auto& fonts = GetHUDFonts();
        return fonts.Body ? fonts.Body : ImGui::GetFont();
    }

    inline ImU32 ColRGBA(float r, float g, float b, float a) noexcept
    {
        return IM_COL32(
            static_cast<int>(std::clamp(r, 0.0f, 1.0f) * 255.0f),
            static_cast<int>(std::clamp(g, 0.0f, 1.0f) * 255.0f),
            static_cast<int>(std::clamp(b, 0.0f, 1.0f) * 255.0f),
            static_cast<int>(std::clamp(a, 0.0f, 1.0f) * 255.0f));
    }

    inline ImU32 ColRGB(const RGB& c, float a = 1.0f) noexcept
    {
        return ColRGBA(c.r, c.g, c.b, a);
    }

    inline RGB LerpRGB(const RGB& a, const RGB& b, float t) noexcept
    {
        const float u = std::clamp(t, 0.0f, 1.0f);
        return { a.r + (b.r - a.r) * u, a.g + (b.g - a.g) * u, a.b + (b.b - a.b) * u };
    }

    inline float EaseOutCubic(float t) noexcept
    {
        const float u = 1.0f - std::clamp(t, 0.0f, 1.0f);
        return 1.0f - u * u * u;
    }

    inline std::uint64_t EntityKey(Engine::Scene::EntityId id) noexcept
    {
        return (static_cast<std::uint64_t>(id.Generation) << 32) | static_cast<std::uint64_t>(id.Index);
    }

    HUDRect ResolveHUDRect(const PlayHUDContext& playHUD) noexcept;
    HUDScaleContext ResolveScaleContext(const PlayHUDContext& playHUD) noexcept;

    // Core geometry primitives
    void DrawQuadMultiColor(
        ImDrawList* dl,
        const ImVec2& p0, const ImVec2& p1, const ImVec2& p2, const ImVec2& p3,
        ImU32 c0, ImU32 c1, ImU32 c2, ImU32 c3);

    void DrawSlantedGradientH(
        ImDrawList* dl,
        float x0, float y0, float x1, float y1,
        float slant,
        ImU32 colLeft, ImU32 colRight);

    void DrawSymmetricBladeBar(
        ImDrawList* dl,
        float x0, float y0, float x1, float y1,
        float bevel,
        ImU32 colLeft, ImU32 colRight);

    void DrawSoftSmokeBand(
        ImDrawList* dl,
        float x0, float y0, float x1, float y1,
        float centerAlpha,
        const RGB& tint = kObsidian);

    void DrawLeftSmokeFade(
        ImDrawList* dl,
        float x0, float y0, float x1, float y1,
        float leftAlpha,
        const RGB& tint = kObsidian);

    void DrawRightSmokeFade(
        ImDrawList* dl,
        float x0, float y0, float x1, float y1,
        float rightAlpha,
        const RGB& tint = kObsidian);

    void DrawGradientHairlineH(
        ImDrawList* dl,
        float x0, float x1, float y, float thickness,
        const RGB& col, float centerAlpha, float edgeAlpha = 0.0f);

    void DrawFadeHairlineLR(
        ImDrawList* dl,
        float x0, float x1, float y, float thickness,
        const RGB& col, float leftAlpha, float rightAlpha = 0.0f);

    void DrawDiamondFilled(ImDrawList* dl, const ImVec2& center, float radius, ImU32 col);
    void DrawDiamondStroke(ImDrawList* dl, const ImVec2& center, float radius, ImU32 col, float thickness = 1.2f);

    void DrawCornerBrackets(
        ImDrawList* dl,
        const ImVec2& p0, const ImVec2& p1,
        float armLen, ImU32 col, float thickness = 1.3f);

    // High-contrast clean UI building blocks (Glanceable Nintendo/Tactical clarity)
    void DrawChamferPlate(
        ImDrawList* dl,
        const ImVec2& p0, const ImVec2& p1,
        float chamfer,
        ImU32 fillCol,
        ImU32 borderCol = 0,
        float borderThickness = 1.2f);

    void DrawCleanGauge(
        ImDrawList* dl,
        const ImVec2& p0, const ImVec2& p1,
        float ratio,
        float trailRatio,
        const RGB& fillLeft,
        const RGB& fillRight,
        const RGB& trailCol,
        float rounding = 3.0f,
        int divisions = 0);

    float CalcKeycapWidth(const char* keyLabel, float fontSize, float padX = 8.0f);

    float DrawKeycap(
        ImDrawList* dl,
        const ImVec2& pos,
        const char* keyLabel,
        float fontSize,
        const RGB& accent = kAstralWhite,
        float alpha = 1.0f,
        bool highlighted = false);

    float DrawStatusBadge(
        ImDrawList* dl,
        const ImVec2& pos,
        const char* text,
        float fontSize,
        const RGB& accent,
        float alpha = 1.0f);

    // Clean vector icons (instant visual recognition without reading text)
    void DrawHeavySwordIcon(ImDrawList* dl, const ImVec2& center, float radius, ImU32 col);
    void DrawDualBladesIcon(ImDrawList* dl, const ImVec2& center, float radius, ImU32 col);
    void DrawLockIcon(ImDrawList* dl, const ImVec2& center, float radius, ImU32 col);
    void DrawCheckIcon(ImDrawList* dl, const ImVec2& center, float radius, ImU32 col, float thickness = 2.0f);
    void DrawEnemyPipIcon(ImDrawList* dl, const ImVec2& center, float radius, ImU32 col);

    // Crisp typography helpers
    void DrawTextShadow(
        ImDrawList* dl, ImFont* font, float size,
        const ImVec2& pos, ImU32 col, const char* text,
        float shadowAlpha = 0.80f, float offset = 1.5f);

    void DrawTextWithHalo(
        ImDrawList* dl, ImFont* font, float size,
        const ImVec2& pos, ImU32 col, const RGB& haloRgb, float haloAlpha, const char* text);

    float CalcTrackedTextWidth(ImFont* font, float size, const char* text, float extraSpacing);

    void DrawTrackedText(
        ImDrawList* dl, ImFont* font, float size,
        const ImVec2& pos, ImU32 col, const char* text,
        float extraSpacing, float shadowAlpha = 0.80f,
        const RGB* haloRgb = nullptr, float haloAlpha = 0.0f);
} // namespace Game::UI
