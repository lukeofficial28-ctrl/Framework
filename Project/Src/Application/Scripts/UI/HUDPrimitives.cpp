#include "Application/Scripts/UI/HUDPrimitives.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace Game::UI
{
    namespace
    {
        GameHUDFonts g_hudFonts{};
        HUDRuntimeAnimState g_anim{};
    } // namespace

    void SetHUDFonts(const GameHUDFonts& fonts) noexcept
    {
        g_hudFonts = fonts;
    }

    const GameHUDFonts& GetHUDFonts() noexcept
    {
        return g_hudFonts;
    }

    HUDRuntimeAnimState& GetHUDAnimState() noexcept
    {
        return g_anim;
    }

    void TrailGauge::Update(float currentRatio, float dt, float nowSec, float holdSec, float catchupSpeed) noexcept
    {
        currentRatio = std::clamp(currentRatio, 0.0f, 1.0f);
        lastSeenTime = nowSec;
        if (!initialized)
        {
            trailRatio = currentRatio;
            lastRatio = currentRatio;
            holdTimer = 0.0f;
            hitFlash = 0.0f;
            initialized = true;
            return;
        }
        if (currentRatio < lastRatio - 0.002f)
        {
            holdTimer = holdSec;
            hitFlash = 1.0f;
        }
        else if (currentRatio > trailRatio)
        {
            trailRatio = currentRatio;
        }
        lastRatio = currentRatio;

        if (holdTimer > 0.0f)
        {
            holdTimer = std::max(0.0f, holdTimer - dt);
        }
        else if (trailRatio > currentRatio)
        {
            trailRatio = std::max(currentRatio, trailRatio - catchupSpeed * dt);
        }
        hitFlash = std::max(0.0f, hitFlash - dt * 3.8f);
    }

    float HUDRuntimeAnimState::ComputeCombatDt(float nowSec) noexcept
    {
        if (lastCombatTime < 0.0f || nowSec < lastCombatTime)
        {
            lastCombatTime = nowSec;
            return 0.016f;
        }
        const float dt = std::clamp(nowSec - lastCombatTime, 0.0f, 0.10f);
        lastCombatTime = nowSec;
        return dt;
    }

    float HUDRuntimeAnimState::ComputeOverlayDt(float nowSec) noexcept
    {
        if (lastOverlayTime < 0.0f || nowSec < lastOverlayTime)
        {
            lastOverlayTime = nowSec;
            return 0.016f;
        }
        const float dt = std::clamp(nowSec - lastOverlayTime, 0.0f, 0.10f);
        lastOverlayTime = nowSec;
        return dt;
    }

    void HUDRuntimeAnimState::PruneStaleTrails(float nowSec)
    {
        if (entityHpTrails.size() > 64)
        {
            for (auto it = entityHpTrails.begin(); it != entityHpTrails.end(); )
            {
                if (nowSec - it->second.lastSeenTime > 6.0f) it = entityHpTrails.erase(it);
                else ++it;
            }
        }
        if (entityShieldTrails.size() > 32)
        {
            for (auto it = entityShieldTrails.begin(); it != entityShieldTrails.end(); )
            {
                if (nowSec - it->second.lastSeenTime > 6.0f) it = entityShieldTrails.erase(it);
                else ++it;
            }
        }
    }

    HUDRect ResolveHUDRect(const PlayHUDContext& playHUD) noexcept
    {
        if (playHUD.HasCustomViewport && playHUD.ViewportW > 32.0f && playHUD.ViewportH > 32.0f)
        {
            return { ImVec2(playHUD.ViewportX, playHUD.ViewportY), ImVec2(playHUD.ViewportW, playHUD.ViewportH) };
        }
        const ImGuiViewport* mainVp = ImGui::GetMainViewport();
        return { mainVp->Pos, mainVp->Size };
    }

    HUDScaleContext ResolveScaleContext(const PlayHUDContext& playHUD) noexcept
    {
        const HUDRect r = ResolveHUDRect(playHUD);
        const float uScale = playHUD.UserConfigPtr ? playHUD.UserConfigPtr->Data().HUDScale : playHUD.HUDScale;
        return HUDScaleContext::Compute(r.Pos, r.Size, uScale);
    }

    void DrawQuadMultiColor(
        ImDrawList* dl,
        const ImVec2& p0, const ImVec2& p1, const ImVec2& p2, const ImVec2& p3,
        ImU32 c0, ImU32 c1, ImU32 c2, ImU32 c3)
    {
        if (((c0 | c1 | c2 | c3) & IM_COL32_A_MASK) == 0) return;
        const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
        dl->PrimReserve(6, 4);
        const ImDrawIdx idx = static_cast<ImDrawIdx>(dl->_VtxCurrentIdx);
        dl->PrimWriteVtx(p0, uv, c0);
        dl->PrimWriteVtx(p1, uv, c1);
        dl->PrimWriteVtx(p2, uv, c2);
        dl->PrimWriteVtx(p3, uv, c3);
        dl->PrimWriteIdx(idx);
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(idx + 1));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(idx + 2));
        dl->PrimWriteIdx(idx);
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(idx + 2));
        dl->PrimWriteIdx(static_cast<ImDrawIdx>(idx + 3));
    }

    void DrawSlantedGradientH(
        ImDrawList* dl,
        float x0, float y0, float x1, float y1,
        float slant,
        ImU32 colLeft, ImU32 colRight)
    {
        if (x1 <= x0 + 0.25f || y1 <= y0 + 0.25f) return;
        const ImVec2 tl(x0 + slant, y0);
        const ImVec2 tr(x1 + slant, y0);
        const ImVec2 br(x1, y1);
        const ImVec2 bl(x0, y1);
        DrawQuadMultiColor(dl, tl, tr, br, bl, colLeft, colRight, colRight, colLeft);
    }

    void DrawSymmetricBladeBar(
        ImDrawList* dl,
        float x0, float y0, float x1, float y1,
        float bevel,
        ImU32 colLeft, ImU32 colRight)
    {
        if (x1 <= x0 + 0.5f || y1 <= y0 + 0.5f) return;
        const float b = std::min(bevel, (x1 - x0) * 0.45f);
        const ImVec2 tl(x0 + b, y0);
        const ImVec2 tr(x1, y0);
        const ImVec2 br(x1 - b, y1);
        const ImVec2 bl(x0, y1);
        DrawQuadMultiColor(dl, tl, tr, br, bl, colLeft, colRight, colRight, colLeft);
    }

    void DrawSoftSmokeBand(
        ImDrawList* dl,
        float x0, float y0, float x1, float y1,
        float centerAlpha,
        const RGB& tint)
    {
        const float midX = (x0 + x1) * 0.5f;
        const ImU32 edge = ColRGB(tint, 0.0f);
        const ImU32 mid  = ColRGB(tint, centerAlpha);
        dl->AddRectFilledMultiColor(ImVec2(x0, y0), ImVec2(midX, y1), edge, mid, mid, edge);
        dl->AddRectFilledMultiColor(ImVec2(midX, y0), ImVec2(x1, y1), mid, edge, edge, mid);
    }

    void DrawLeftSmokeFade(
        ImDrawList* dl,
        float x0, float y0, float x1, float y1,
        float leftAlpha,
        const RGB& tint)
    {
        const ImU32 cL = ColRGB(tint, leftAlpha);
        const ImU32 cR = ColRGB(tint, 0.0f);
        dl->AddRectFilledMultiColor(ImVec2(x0, y0), ImVec2(x1, y1), cL, cR, cR, cL);
    }

    void DrawRightSmokeFade(
        ImDrawList* dl,
        float x0, float y0, float x1, float y1,
        float rightAlpha,
        const RGB& tint)
    {
        const ImU32 cL = ColRGB(tint, 0.0f);
        const ImU32 cR = ColRGB(tint, rightAlpha);
        dl->AddRectFilledMultiColor(ImVec2(x0, y0), ImVec2(x1, y1), cL, cR, cR, cL);
    }

    void DrawGradientHairlineH(
        ImDrawList* dl,
        float x0, float x1, float y, float thickness,
        const RGB& col, float centerAlpha, float edgeAlpha)
    {
        const float midX = (x0 + x1) * 0.5f;
        const float h = thickness * 0.5f;
        const ImU32 cEdge = ColRGB(col, edgeAlpha);
        const ImU32 cMid  = ColRGB(col, centerAlpha);
        dl->AddRectFilledMultiColor(ImVec2(x0, y - h), ImVec2(midX, y + h), cEdge, cMid, cMid, cEdge);
        dl->AddRectFilledMultiColor(ImVec2(midX, y - h), ImVec2(x1, y + h), cMid, cEdge, cEdge, cMid);
    }

    void DrawFadeHairlineLR(
        ImDrawList* dl,
        float x0, float x1, float y, float thickness,
        const RGB& col, float leftAlpha, float rightAlpha)
    {
        const float h = thickness * 0.5f;
        const ImU32 cL = ColRGB(col, leftAlpha);
        const ImU32 cR = ColRGB(col, rightAlpha);
        dl->AddRectFilledMultiColor(ImVec2(x0, y - h), ImVec2(x1, y + h), cL, cR, cR, cL);
    }

    void DrawDiamondFilled(ImDrawList* dl, const ImVec2& center, float radius, ImU32 col)
    {
        ImVec2 pts[4] = {
            ImVec2(center.x, center.y - radius),
            ImVec2(center.x + radius, center.y),
            ImVec2(center.x, center.y + radius),
            ImVec2(center.x - radius, center.y)
        };
        dl->AddConvexPolyFilled(pts, 4, col);
    }

    void DrawDiamondStroke(ImDrawList* dl, const ImVec2& center, float radius, ImU32 col, float thickness)
    {
        ImVec2 pts[4] = {
            ImVec2(center.x, center.y - radius),
            ImVec2(center.x + radius, center.y),
            ImVec2(center.x, center.y + radius),
            ImVec2(center.x - radius, center.y)
        };
        dl->AddPolyline(pts, 4, col, ImDrawFlags_Closed, thickness);
    }

    void DrawCornerBrackets(
        ImDrawList* dl,
        const ImVec2& p0, const ImVec2& p1,
        float armLen, ImU32 col, float thickness)
    {
        dl->AddLine(p0, ImVec2(p0.x + armLen, p0.y), col, thickness);
        dl->AddLine(p0, ImVec2(p0.x, p0.y + armLen), col, thickness);
        dl->AddLine(ImVec2(p1.x, p0.y), ImVec2(p1.x - armLen, p0.y), col, thickness);
        dl->AddLine(ImVec2(p1.x, p0.y), ImVec2(p1.x, p0.y + armLen), col, thickness);
        dl->AddLine(ImVec2(p0.x, p1.y), ImVec2(p0.x + armLen, p1.y), col, thickness);
        dl->AddLine(ImVec2(p0.x, p1.y), ImVec2(p0.x, p1.y - armLen), col, thickness);
        dl->AddLine(p1, ImVec2(p1.x - armLen, p1.y), col, thickness);
        dl->AddLine(p1, ImVec2(p1.x, p1.y - armLen), col, thickness);
    }

    // Razor-sharp obsidian architectural plate (0px rounding, crisp diagonal chamfer + corner ticks)
    void DrawChamferPlate(
        ImDrawList* dl,
        const ImVec2& p0, const ImVec2& p1,
        float chamfer,
        ImU32 fillCol,
        ImU32 borderCol,
        float borderThickness)
    {
        const float w = p1.x - p0.x;
        const float h = p1.y - p0.y;
        if (w <= 1.0f || h <= 1.0f) return;

        const float maxC = std::max(0.0f, std::min(w, h) * 0.45f);
        const float c = std::clamp(chamfer, 0.0f, maxC);
        if (c < 0.5f)
        {
            if ((fillCol & IM_COL32_A_MASK) != 0)
                dl->AddRectFilled(p0, p1, fillCol, 0.0f);
            if ((borderCol & IM_COL32_A_MASK) != 0)
                dl->AddRect(p0, p1, borderCol, 0.0f, 0, borderThickness);
            return;
        }

        ImVec2 pts[6] = {
            ImVec2(p0.x, p0.y),
            ImVec2(p1.x - c, p0.y),
            ImVec2(p1.x, p0.y + c),
            ImVec2(p1.x, p1.y),
            ImVec2(p0.x + c, p1.y),
            ImVec2(p0.x, p1.y - c)
        };
        if ((fillCol & IM_COL32_A_MASK) != 0)
            dl->AddConvexPolyFilled(pts, 6, fillCol);
        if ((borderCol & IM_COL32_A_MASK) != 0)
            dl->AddPolyline(pts, 6, borderCol, ImDrawFlags_Closed, borderThickness);
    }

    // Sharp Slanted Cyber-Blade Gauge (Zero cute rounded pills! Pure razor-edge SF aesthetic)
    void DrawCleanGauge(
        ImDrawList* dl,
        const ImVec2& p0, const ImVec2& p1,
        float ratio,
        float trailRatio,
        const RGB& fillLeft,
        const RGB& fillRight,
        const RGB& trailCol,
        float slantAmount,
        int divisions)
    {
        const float w = p1.x - p0.x;
        const float h = p1.y - p0.y;
        if (w <= 1.0f || h <= 1.0f) return;

        ratio      = std::clamp(ratio, 0.0f, 1.0f);
        trailRatio = std::clamp(trailRatio, 0.0f, 1.0f);
        const float slant = std::clamp(slantAmount > 0.1f ? slantAmount * 2.2f : h * 0.55f, 2.0f, h * 0.90f);

        // Deep obsidian recessed blade track
        DrawSlantedGradientH(
            dl, p0.x - 1.0f, p0.y - 1.0f, p1.x + 1.0f, p1.y + 1.0f, slant,
            ColRGB(kObsidian, 0.90f), ColRGB(kObsidian, 0.72f));
        DrawSlantedGradientH(
            dl, p0.x, p0.y, p1.x, p1.y, slant,
            ColRGB(kPlateDark, 0.86f), ColRGB(kObsidian, 0.78f));

        // Delayed damage flash trail
        if (trailRatio > ratio + 0.002f)
        {
            const float tx1 = p0.x + w * trailRatio;
            DrawSlantedGradientH(
                dl, p0.x, p0.y, tx1, p1.y, slant,
                ColRGB(trailCol, 0.86f), ColRGB(kAstralWhite, 0.96f));
        }

        // Razor-edged active energy fill + bright leading cutting edge
        if (ratio > 0.002f)
        {
            const float fx1 = p0.x + w * ratio;
            DrawSlantedGradientH(
                dl, p0.x, p0.y, fx1, p1.y, slant,
                ColRGB(fillLeft, 0.96f), ColRGB(fillRight, 1.0f));
            // Specular razor top highlight
            dl->AddLine(ImVec2(p0.x + slant, p0.y), ImVec2(fx1 + slant, p0.y), ColRGB(kAstralWhite, 0.72f), 1.2f);
            // Hot leading blade glint
            dl->AddLine(ImVec2(fx1 + slant, p0.y), ImVec2(fx1, p1.y), ColRGB(kAstralWhite, 0.95f), 2.0f);
        }

        // Slanted calibration cutouts
        if (divisions > 1)
        {
            for (int i = 1; i < divisions; ++i)
            {
                const float x = p0.x + w * (static_cast<float>(i) / static_cast<float>(divisions));
                dl->AddLine(ImVec2(x + slant, p0.y), ImVec2(x, p1.y), ColRGB(kObsidian, 0.78f), 1.6f);
            }
        }

        // Razor thin bottom hairline
        DrawFadeHairlineLR(dl, p0.x, p1.x + slant * 0.4f, p1.y + 1.5f, 1.0f, fillRight, 0.55f, 0.08f);
    }

    float CalcKeycapWidth(const char* keyLabel, float fontSize, float padX)
    {
        if (!keyLabel || keyLabel[0] == '\0') return 0.0f;
        ImFont* font = PickUIFont(fontSize);
        const ImVec2 tsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, keyLabel);
        const float minW = fontSize + padX * 1.4f;
        return std::max(minW, tsz.x + padX * 2.0f);
    }

    // 0px Sharp Gunmetal Tactical Keycap (Zero rounded cute pills!)
    float DrawKeycap(
        ImDrawList* dl,
        const ImVec2& pos,
        const char* keyLabel,
        float fontSize,
        const RGB& accent,
        float alpha,
        bool highlighted)
    {
        if (!keyLabel || keyLabel[0] == '\0') return 0.0f;
        ImFont* font = PickUIFont(fontSize);
        const float padX = std::max(7.0f, fontSize * 0.50f);
        const float padY = std::max(2.5f, fontSize * 0.18f);
        const ImVec2 tsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, keyLabel);
        const float w = std::max(fontSize + padX * 1.4f, tsz.x + padX * 2.0f);
        const float h = tsz.y + padY * 2.0f;
        const ImVec2 p1(pos.x + w, pos.y + h);

        const ImU32 bgCol  = highlighted ? ColRGB(accent, 0.90f * alpha) : ColRGB(kObsidian, 0.88f * alpha);
        const ImU32 rimCol = ColRGB(accent, (highlighted ? 1.0f : 0.72f) * alpha);
        const ImU32 txtCol = highlighted ? ColRGB(kObsidian, alpha) : ColRGB(kAstralWhite, 0.98f * alpha);

        DrawChamferPlate(dl, pos, p1, 4.0f, bgCol, rimCol, highlighted ? 1.5f : 1.1f);
        if (!highlighted)
        {
            dl->AddRectFilled(pos, ImVec2(pos.x + 2.5f, p1.y - 3.0f), ColRGB(accent, 0.90f * alpha));
        }

        const ImVec2 tPos(pos.x + (w - tsz.x) * 0.5f + 0.5f, pos.y + (h - tsz.y) * 0.5f);
        if (highlighted)
            dl->AddText(font, fontSize, tPos, txtCol, keyLabel);
        else
            DrawTextShadow(dl, font, fontSize, tPos, txtCol, keyLabel, 0.80f, 1.0f);

        return w;
    }

    // Razor-sharp tactical status strip badge (0px rounding, bold left fang bar)
    float DrawStatusBadge(
        ImDrawList* dl,
        const ImVec2& pos,
        const char* text,
        float fontSize,
        const RGB& accent,
        float alpha)
    {
        if (!text || text[0] == '\0') return 0.0f;
        ImFont* font = PickUIFont(fontSize);
        const float padX = std::max(9.0f, fontSize * 0.60f);
        const float padY = std::max(2.5f, fontSize * 0.20f);
        const ImVec2 tsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
        const float w = tsz.x + padX * 2.0f + 3.0f;
        const float h = tsz.y + padY * 2.0f;
        const ImVec2 p1(pos.x + w, pos.y + h);

        DrawChamferPlate(
            dl, pos, p1, 5.0f,
            ColRGB(LerpRGB(kObsidian, accent, 0.16f), 0.90f * alpha),
            ColRGB(accent, 0.78f * alpha), 1.1f);
        dl->AddRectFilled(pos, ImVec2(pos.x + 3.0f, p1.y - 4.0f), ColRGB(accent, 0.98f * alpha));
        DrawTextShadow(dl, font, fontSize, ImVec2(pos.x + padX + 2.0f, pos.y + padY), ColRGB(kAstralWhite, alpha), text, 0.82f, 1.0f);
        return w;
    }

    void DrawHeavySwordIcon(ImDrawList* dl, const ImVec2& c, float r, ImU32 col)
    {
        const ImVec2 tip(c.x + r * 0.82f, c.y - r * 0.82f);
        const ImVec2 bL(c.x - r * 0.22f, c.y + r * 0.04f);
        const ImVec2 bR(c.x + r * 0.04f, c.y + r * 0.30f);
        const ImVec2 midL(c.x + r * 0.44f, c.y - r * 0.64f);
        const ImVec2 midR(c.x + r * 0.64f, c.y - r * 0.44f);
        ImVec2 blade[5] = { bL, midL, tip, midR, bR };
        dl->AddConvexPolyFilled(blade, 5, col);
        dl->AddLine(ImVec2(c.x - r * 0.44f, c.y - r * 0.08f), ImVec2(c.x + r * 0.08f, c.y + r * 0.44f), col, std::max(1.8f, r * 0.22f));
        dl->AddLine(ImVec2(c.x - r * 0.18f, c.y + r * 0.18f), ImVec2(c.x - r * 0.66f, c.y + r * 0.66f), col, std::max(1.8f, r * 0.20f));
    }

    void DrawDualBladesIcon(ImDrawList* dl, const ImVec2& c, float r, ImU32 col)
    {
        const float th = std::max(1.8f, r * 0.20f);
        dl->AddLine(ImVec2(c.x - r * 0.76f, c.y - r * 0.76f), ImVec2(c.x + r * 0.68f, c.y + r * 0.68f), col, th);
        dl->AddLine(ImVec2(c.x + r * 0.76f, c.y - r * 0.76f), ImVec2(c.x - r * 0.68f, c.y + r * 0.68f), col, th);
        DrawDiamondFilled(dl, ImVec2(c.x - r * 0.56f, c.y + r * 0.56f), r * 0.18f, col);
        DrawDiamondFilled(dl, ImVec2(c.x + r * 0.56f, c.y + r * 0.56f), r * 0.18f, col);
    }

    void DrawLockIcon(ImDrawList* dl, const ImVec2& c, float r, ImU32 col)
    {
        const float bw = r * 0.64f;
        const float bh = r * 0.52f;
        dl->AddRectFilled(ImVec2(c.x - bw, c.y - bh * 0.12f), ImVec2(c.x + bw, c.y + bh * 0.95f), col, 0.0f);
        dl->PathClear();
        dl->PathArcTo(ImVec2(c.x, c.y - bh * 0.12f), bw * 0.62f, kPi, kTwoPi, 10);
        dl->PathStroke(col, 0, std::max(1.6f, r * 0.20f));
    }

    void DrawCheckIcon(ImDrawList* dl, const ImVec2& c, float r, ImU32 col, float thickness)
    {
        ImVec2 pts[3] = {
            ImVec2(c.x - r * 0.62f, c.y + r * 0.04f),
            ImVec2(c.x - r * 0.15f, c.y + r * 0.52f),
            ImVec2(c.x + r * 0.68f, c.y - r * 0.48f)
        };
        dl->AddPolyline(pts, 3, col, 0, thickness);
    }

    void DrawEnemyPipIcon(ImDrawList* dl, const ImVec2& c, float r, ImU32 col)
    {
        DrawDiamondFilled(dl, c, r, col);
        DrawDiamondStroke(dl, c, r * 1.42f, col, 1.2f);
    }

    void DrawTextShadow(
        ImDrawList* dl, ImFont* font, float size,
        const ImVec2& pos, ImU32 col, const char* text,
        float shadowAlpha, float offset)
    {
        if (!text || text[0] == '\0') return;
        const float a = static_cast<float>((col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
        dl->AddText(font, size, ImVec2(pos.x + offset, pos.y + offset), ColRGBA(0.0f, 0.0f, 0.0f, shadowAlpha * a), text);
        dl->AddText(font, size, pos, col, text);
    }

    void DrawTextWithHalo(
        ImDrawList* dl, ImFont* font, float size,
        const ImVec2& pos, ImU32 col, const RGB& haloRgb, float haloAlpha, const char* text)
    {
        if (!text || text[0] == '\0') return;
        const float a = static_cast<float>((col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
        if (haloAlpha > 0.01f)
        {
            const ImU32 hCol = ColRGB(haloRgb, haloAlpha * a);
            dl->AddText(font, size, ImVec2(pos.x - 1.5f, pos.y), hCol, text);
            dl->AddText(font, size, ImVec2(pos.x + 1.5f, pos.y), hCol, text);
            dl->AddText(font, size, ImVec2(pos.x, pos.y - 1.5f), hCol, text);
            dl->AddText(font, size, ImVec2(pos.x, pos.y + 1.5f), hCol, text);
        }
        DrawTextShadow(dl, font, size, pos, col, text, 0.85f, 1.6f);
    }

    float CalcTrackedTextWidth(ImFont* font, float size, const char* text, float extraSpacing)
    {
        if (!text || text[0] == '\0') return 0.0f;
        float w = 0.0f;
        int count = 0;
        const char* p = text;
        while (*p)
        {
            const char* next = p + 1;
            while ((*next & 0xC0) == 0x80) ++next;
            w += font->CalcTextSizeA(size, FLT_MAX, 0.0f, p, next).x;
            ++count;
            p = next;
        }
        if (count > 1) w += extraSpacing * static_cast<float>(count - 1);
        return w;
    }

    void DrawTrackedText(
        ImDrawList* dl, ImFont* font, float size,
        const ImVec2& pos, ImU32 col, const char* text,
        float extraSpacing, float shadowAlpha,
        const RGB* haloRgb, float haloAlpha)
    {
        if (!text || text[0] == '\0') return;
        const float a = static_cast<float>((col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f;
        float cx = pos.x;
        const char* p = text;
        while (*p)
        {
            const char* next = p + 1;
            while ((*next & 0xC0) == 0x80) ++next;
            if (haloRgb && haloAlpha > 0.01f)
            {
                const ImU32 hc = ColRGB(*haloRgb, haloAlpha * a);
                dl->AddText(font, size, ImVec2(cx - 1.5f, pos.y), hc, p, next);
                dl->AddText(font, size, ImVec2(cx + 1.5f, pos.y), hc, p, next);
                dl->AddText(font, size, ImVec2(cx, pos.y - 1.5f), hc, p, next);
                dl->AddText(font, size, ImVec2(cx, pos.y + 1.5f), hc, p, next);
            }
            if (shadowAlpha > 0.01f)
            {
                dl->AddText(font, size, ImVec2(cx + 2.0f, pos.y + 2.0f), ColRGBA(0.0f, 0.0f, 0.0f, shadowAlpha * a), p, next);
            }
            dl->AddText(font, size, ImVec2(cx, pos.y), col, p, next);
            cx += font->CalcTextSizeA(size, FLT_MAX, 0.0f, p, next).x + extraSpacing;
            p = next;
        }
    }
} // namespace Game::UI
