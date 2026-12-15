#pragma once

#include "Application/Scripts/UI/GameHUD.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>

namespace Game::UI
{
    // Dynamic resolution-aware scaling context (1920x1080 reference, user HUDScale multiplied).
    // Guarantees readable typography and proportional spacing from 720p/Editor viewport up to 4K.
    struct HUDScaleContext
    {
        ImVec2 Origin{ 0.0f, 0.0f };
        ImVec2 Size{ 1280.0f, 720.0f };
        float LayoutScale = 1.0f;
        float FontScale   = 1.0f;
        float SafePadX    = 36.0f;
        float SafePadY    = 28.0f;

        static HUDScaleContext Compute(const ImVec2& pos, const ImVec2& size, float userHudScale = 1.0f) noexcept
        {
            HUDScaleContext ctx{};
            ctx.Origin = pos;
            ctx.Size   = ImVec2(std::max(size.x, 320.0f), std::max(size.y, 240.0f));
            const float base = std::min(ctx.Size.x / 1920.0f, ctx.Size.y / 1080.0f);
            const float u    = std::clamp(userHudScale, 0.80f, 1.25f);
            ctx.LayoutScale  = std::clamp(base * u, 0.62f, 1.55f);
            ctx.FontScale    = std::clamp(base * u, 0.72f, 1.55f);
            ctx.SafePadX     = std::max(22.0f, ctx.Size.x * 0.028f);
            ctx.SafePadY     = std::max(18.0f, ctx.Size.y * 0.032f);
            return ctx;
        }

        // Scale a layout dimension (1080p reference pixels)
        [[nodiscard]] float S(float px1080) const noexcept
        {
            return px1080 * LayoutScale;
        }

        // Scale a font size with a readability floor (never drops into illegible 9px soup!)
        [[nodiscard]] float F(float px1080, float minPx = 13.0f) const noexcept
        {
            return std::max(minPx, px1080 * FontScale);
        }

        [[nodiscard]] ImVec2 Max() const noexcept
        {
            return ImVec2(Origin.x + Size.x, Origin.y + Size.y);
        }

        [[nodiscard]] float CenterX() const noexcept
        {
            return Origin.x + Size.x * 0.5f;
        }

        [[nodiscard]] float CenterY() const noexcept
        {
            return Origin.y + Size.y * 0.5f;
        }
    };

    // Selects the closest native-rasterized Japanese+Latin font for crisp rendering
    inline ImFont* PickUIFont(float targetSizePx) noexcept
    {
        const GameHUDFonts& f = GameHUDRenderer::GetFonts();
        if (targetSizePx <= 15.5f && f.Small)   return f.Small;
        if (targetSizePx <= 20.5f && f.Body)    return f.Body;
        if (targetSizePx <= 28.0f && f.Subhead) return f.Subhead;
        if (f.Display)                          return f.Display;
        return ImGui::GetFont();
    }

    // Selects crisp large Latin/numeric font (digits, S/A/B/C rank, ASCII headings)
    inline ImFont* PickNumericFont(float targetSizePx) noexcept
    {
        const GameHUDFonts& f = GameHUDRenderer::GetFonts();
        if (targetSizePx >= 64.0f && f.Hero)    return f.Hero;
        if (targetSizePx >= 40.0f && f.Large)   return f.Large;
        if (targetSizePx >= 26.0f && f.Display) return f.Display;
        if (targetSizePx >= 19.0f && f.Subhead) return f.Subhead;
        if (f.Telemetry)                        return f.Telemetry;
        return ImGui::GetFont();
    }
} // namespace Game::UI
