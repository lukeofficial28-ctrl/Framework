#include "Application/Scripts/UI/HUDCombatModules.h"
#include "Application/Scripts/UI/HUDLocalization.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>

namespace Game::UI
{
    void DrawPlayerStatusHUD(const CombatDrawArgs& args)
    {
        if (!args.Player || !args.HUD || !args.DrawList) return;
        ImDrawList* dl = args.DrawList;
        const HUDScaleContext& sc = args.Scale;
        const PlayHUDContext& hud = *args.HUD;
        const auto& combat = args.Player->Combat;

        const float hpRatio = (combat.MaxHP > 0.0f)
            ? std::clamp(combat.CurrentHP / combat.MaxHP, 0.0f, 1.0f)
            : 0.0f;
        const float ultTarget = std::clamp(hud.UltPoints, 0.0f, 1.0f);
        auto& anim = GetHUDAnimState();
        anim.playerHpTrail.Update(hpRatio, args.Dt, hud.TotalTimeSec, 0.28f, 1.35f);
        anim.playerUltSmooth += (ultTarget - anim.playerUltSmooth) * std::min(1.0f, args.Dt * 10.0f);

        const float ultRatio = std::clamp(anim.playerUltSmooth, 0.0f, 1.0f);
        const bool ultReady  = (ultTarget >= 0.999f);
        const bool lowHp     = (hpRatio <= 0.30f && hpRatio > 0.0f);
        const float t        = hud.TotalTimeSec;
        const float pulse    = 0.5f + 0.5f * std::sin(t * 6.0f);

        // 1. Low-HP Peripheral Crimson Pulse
        if (lowHp)
        {
            const float severity = std::clamp((0.30f - hpRatio) / 0.30f, 0.25f, 1.0f);
            const float a = (0.35f + 0.65f * pulse) * severity * 0.22f;
            const float edgeH = sc.Size.y * 0.13f;
            const float edgeW = sc.Size.x * 0.07f;
            const ImU32 cRed = ColRGB(kBladeCrimson, a);
            const ImU32 c0   = ColRGB(kBladeCrimson, 0.0f);
            const ImVec2 p0 = sc.Origin;
            const ImVec2 p1 = sc.Max();
            dl->AddRectFilledMultiColor(p0, ImVec2(p1.x, p0.y + edgeH), cRed, cRed, c0, c0);
            dl->AddRectFilledMultiColor(ImVec2(p0.x, p1.y - edgeH), p1, c0, c0, cRed, cRed);
            dl->AddRectFilledMultiColor(p0, ImVec2(p0.x + edgeW, p1.y), cRed, c0, c0, cRed);
            dl->AddRectFilledMultiColor(ImVec2(p1.x - edgeW, p0.y), p1, c0, cRed, cRed, c0);
        }

        const std::string ultKey = FormatKeyName(
            (hud.PlayerControlsPtr && !hud.PlayerControlsPtr->Data().Ultimate.empty())
                ? hud.PlayerControlsPtr->Data().Ultimate : "R");
        const std::string atkKey = FormatKeyName(
            (hud.PlayerControlsPtr && !hud.PlayerControlsPtr->Data().LightAttack.empty())
                ? hud.PlayerControlsPtr->Data().LightAttack : "LMB");

        // -----------------------------------------------------------------
        // 2. Bottom-Left Dark-SF Cyber-Blade Vital Cluster (4 Glanceable Elements)
        //    [Astrolabe ULT Core] + [Slanted Blade HP] + [Slash Evade Chips] + [Blade Stance]
        // -----------------------------------------------------------------
        const float ringR  = sc.S(40.0f);
        const float baseX  = sc.Origin.x + sc.SafePadX;
        const float bottom = sc.Origin.y + sc.Size.y - sc.SafePadY;
        const ImVec2 coreC(baseX + ringR, bottom - ringR - sc.S(4.0f));

        // --- A. Sharp Astrolabe ULT Core (Single unified indicator, zero duplicate bar!) ---
        // Octagonal obsidian core backing
        ImVec2 octPts[8];
        const float octR = ringR + sc.S(4.0f);
        for (int i = 0; i < 8; ++i)
        {
            const float a = kPi * 0.125f + static_cast<float>(i) * (kTwoPi / 8.0f);
            octPts[i] = ImVec2(coreC.x + std::cos(a) * octR, coreC.y + std::sin(a) * octR);
        }
        dl->AddConvexPolyFilled(octPts, 8, ColRGB(kObsidian, 0.84f));
        dl->AddPolyline(octPts, 8, ColRGB(ultReady ? kAstralGold : kAstralCyan, ultReady ? 0.90f : 0.35f), ImDrawFlags_Closed, 1.3f);

        if (ultReady)
        {
            const float waveT = std::fmod(t * 0.95f, 1.0f);
            DrawDiamondStroke(dl, coreC, ringR + waveT * sc.S(24.0f), ColRGB(kAstralGold, (1.0f - waveT) * 0.65f), sc.S(1.8f));
        }

        // 24 precision perimeter micro-ticks
        for (int i = 0; i < 24; ++i)
        {
            const float ang = -kPi * 0.5f + (static_cast<float>(i) / 24.0f) * kTwoPi;
            const bool major = (i % 6 == 0);
            const float r0 = ringR - sc.S(major ? 5.0f : 2.8f);
            const float r1 = ringR + sc.S(major ? 1.5f : 0.0f);
            const bool lit = (static_cast<float>(i) / 24.0f <= ultRatio + 0.01f);
            const RGB tc = ultReady ? kAstralGold : (lit ? kAstralCyan : kMutedSlate);
            dl->AddLine(
                ImVec2(coreC.x + std::cos(ang) * r0, coreC.y + std::sin(ang) * r0),
                ImVec2(coreC.x + std::cos(ang) * r1, coreC.y + std::sin(ang) * r1),
                ColRGB(tc, lit ? 0.92f : 0.24f), major ? 1.5f : 1.0f);
        }

        // Sharp live charge arc
        const float arcR = ringR - sc.S(7.5f);
        dl->AddCircle(coreC, arcR, ColRGB(kPlateDark, 0.90f), 36, sc.S(3.2f));
        if (ultRatio > 0.005f)
        {
            const float aStart = -kPi * 0.5f;
            const float aEnd   = aStart + kTwoPi * ultRatio;
            dl->PathClear();
            dl->PathArcTo(coreC, arcR, aStart, aEnd, std::max(10, static_cast<int>(ultRatio * 40.0f)));
            dl->PathStroke(ColRGB(ultReady ? kAstralGold : kAstralCyan, 0.98f), 0, sc.S(3.8f));

            const ImVec2 tip(coreC.x + std::cos(aEnd) * arcR, coreC.y + std::sin(aEnd) * arcR);
            DrawDiamondFilled(dl, tip, sc.S(3.2f), ColRGB(kAstralWhite, 1.0f));
        }

        // Inner rotating diamond sight
        const float dAng = t * (ultReady ? 1.8f : 0.35f);
        const float innerR = ringR - sc.S(15.0f);
        ImVec2 dPts[4];
        for (int k = 0; k < 4; ++k)
        {
            const float a = dAng + static_cast<float>(k) * (kPi * 0.5f);
            dPts[k] = ImVec2(coreC.x + std::cos(a) * innerR, coreC.y + std::sin(a) * innerR);
        }
        dl->AddPolyline(dPts, 4, ColRGB(ultReady ? kAstralGold : kIceCyan, ultReady ? (0.65f + 0.35f * pulse) : 0.35f), ImDrawFlags_Closed, 1.1f);

        // Key glyph + numeric percentage
        const float keySz = (ultKey.size() <= 2) ? sc.F(24.0f, 17.0f) : sc.F(15.0f, 12.5f);
        ImFont* keyFont = PickUIFont(keySz);
        const ImVec2 kSz = keyFont->CalcTextSizeA(keySz, FLT_MAX, 0.0f, ultKey.c_str());
        DrawTextWithHalo(
            dl, keyFont, keySz,
            ImVec2(coreC.x - kSz.x * 0.5f, coreC.y - kSz.y * 0.62f),
            ColRGB(ultReady ? kAstralGold : kAstralWhite, 1.0f),
            ultReady ? kWarmAmber : kAstralCyan, ultReady ? 0.45f : 0.20f, ultKey.c_str());

        char ultSub[16]{};
        if (ultReady) std::snprintf(ultSub, sizeof(ultSub), "%s", Tr(TextId::UltReady));
        else          std::snprintf(ultSub, sizeof(ultSub), "%d%%", static_cast<int>(std::round(ultTarget * 100.0f)));
        const float subSz = sc.F(12.5f, 11.5f);
        ImFont* subFont = PickNumericFont(subSz);
        const ImVec2 uSz = subFont->CalcTextSizeA(subSz, FLT_MAX, 0.0f, ultSub);
        DrawTextShadow(
            dl, subFont, subSz,
            ImVec2(coreC.x - uSz.x * 0.5f, coreC.y + sc.S(11.0f)),
            ColRGB(ultReady ? kAstralGold : kIceCyan, 0.96f), ultSub, 0.85f, 1.0f);

        // --- B. Razor Slanted Cyber-Blade HP Bar (Deep Azure -> Ice Cyan / Low HP Crimson) ---
        const float colX  = coreC.x + ringR + sc.S(22.0f);
        const float hpW   = sc.S(340.0f);
        const float hpH   = sc.S(15.0f);
        const float hpY   = coreC.y - ringR + sc.S(8.0f);

        // Subtle atmospheric obsidian wash behind right cluster (no boxy card border!)
        DrawLeftSmokeFade(dl, colX - sc.S(14.0f), hpY - sc.S(8.0f), colX + hpW + sc.S(84.0f), bottom + sc.S(4.0f), 0.56f, kObsidian);

        const RGB hpLeft  = lowHp ? kDeepCrimson : kDeepAzure;
        const RGB hpRight = lowHp ? LerpRGB(kBladeCrimson, kHotScarlet, pulse) : kIceCyan;
        const RGB hpTrail = LerpRGB(kBladeCrimson, kAstralWhite, anim.playerHpTrail.hitFlash * 0.85f);

        DrawCleanGauge(
            dl,
            ImVec2(colX, hpY), ImVec2(colX + hpW, hpY + hpH),
            hpRatio, anim.playerHpTrail.trailRatio,
            hpLeft, hpRight, hpTrail, sc.S(4.5f), 4);

        char hpNum[16]{};
        std::snprintf(hpNum, sizeof(hpNum), "%.0f", std::max(0.0f, combat.CurrentHP));
        const float hpNumSz = sc.F(20.0f, 15.0f);
        ImFont* hpFont = PickNumericFont(hpNumSz);
        const ImVec2 hSz = hpFont->CalcTextSizeA(hpNumSz, FLT_MAX, 0.0f, hpNum);
        DrawTextShadow(
            dl, hpFont, hpNumSz,
            ImVec2(colX + hpW + sc.S(16.0f), hpY + (hpH - hSz.y) * 0.5f),
            ColRGB(lowHp ? kHotScarlet : kAstralWhite, 0.98f), hpNum, 0.85f, 1.3f);

        // --- C. Sharp Slanted Evade Charge Blades + Plunge Cooldown Badge ---
        const float evY      = hpY + hpH + sc.S(11.0f);
        const int maxCharges = std::max(1, hud.MaxDodgeCharges);
        const int curCharges = std::clamp(hud.DodgeCharges, 0, maxCharges);
        const float regen    = std::clamp(hud.DodgeChargeRegenRatio, 0.0f, 1.0f);
        const float segW     = sc.S(54.0f);
        const float segH     = sc.S(9.0f);
        const float segGap   = sc.S(9.0f);
        const float segSlant = sc.S(6.5f);

        for (int ci = 0; ci < maxCharges; ++ci)
        {
            const float sx0 = colX + static_cast<float>(ci) * (segW + segGap);
            const float sx1 = sx0 + segW;
            DrawSlantedGradientH(dl, sx0, evY, sx1, evY + segH, segSlant, ColRGB(kObsidian, 0.86f), ColRGB(kPlateDark, 0.65f));
            if (ci < curCharges)
            {
                DrawSlantedGradientH(dl, sx0, evY, sx1, evY + segH, segSlant, ColRGB(kAstralCyan, 0.94f), ColRGB(kIceCyan, 1.0f));
                dl->AddLine(ImVec2(sx0 + segSlant, evY), ImVec2(sx1 + segSlant, evY), ColRGB(kAstralWhite, 0.80f), 1.2f);
            }
            else if (ci == curCharges && regen > 0.01f)
            {
                DrawSlantedGradientH(dl, sx0, evY, sx0 + segW * regen, evY + segH, segSlant, ColRGB(kDeepAzure, 0.85f), ColRGB(kAstralCyan, 0.88f));
            }
            // Razor underline
            dl->AddLine(ImVec2(sx0, evY + segH + 1.0f), ImVec2(sx1, evY + segH + 1.0f),
                ColRGB(ci < curCharges ? kIceCyan : kMutedSlate, ci < curCharges ? 0.72f : 0.25f), 1.0f);
        }

        if (hud.PlungeCooldownRemaining > 0.05f)
        {
            const float plX = colX + static_cast<float>(maxCharges) * (segW + segGap) + sc.S(12.0f);
            char plBuf[32]{};
            std::snprintf(plBuf, sizeof(plBuf), "%s %.1fs", Tr(TextId::PlungeShort), hud.PlungeCooldownRemaining);
            DrawStatusBadge(dl, ImVec2(plX, evY - sc.S(5.0f)), plBuf, sc.F(13.0f, 12.0f), kWarmAmber, 0.96f);
        }

        // --- D. Sharp Slanted Stance Blades ([1] Heavy / [2] Speed — Pure Edge, Zero Fluff) ---
        const bool isSpeed    = hud.EquippedWeaponId && (std::string(hud.EquippedWeaponId) == "weapon_dualblades");
        const float swapFlash = std::clamp(hud.WeaponSwapFlashTimer / 0.40f, 0.0f, 1.0f);
        const float stY       = evY + segH + sc.S(12.0f);
        const float tabH      = sc.S(28.0f);
        const float tabSlant  = sc.S(8.0f);
        const float tabFontSz = sc.F(15.0f, 13.0f);
        ImFont* tabFont = PickUIFont(tabFontSz);

        auto drawStanceBlade = [&](float x0, const char* keyNum, const char* lbl, bool active, bool speedIcon, const RGB& accent) -> float
        {
            const ImVec2 lsz = tabFont->CalcTextSizeA(tabFontSz, FLT_MAX, 0.0f, lbl);
            const float padL = sc.S(12.0f);
            const float keyW = sc.S(18.0f);
            const float icoW = sc.S(22.0f);
            const float padR = sc.S(14.0f);
            const float w    = padL + keyW + icoW + lsz.x + padR;
            const float x1   = x0 + w;

            const float flashBoost = active ? swapFlash : 0.0f;
            const RGB fillL = active ? LerpRGB(kObsidian, accent, 0.24f + 0.34f * flashBoost) : kObsidian;
            const RGB fillR = active ? LerpRGB(kObsidian, accent, 0.08f + 0.20f * flashBoost) : kObsidian;

            DrawSlantedGradientH(dl, x0, stY, x1, stY + tabH, tabSlant,
                ColRGB(fillL, active ? 0.92f : 0.50f),
                ColRGB(fillR, active ? 0.78f : 0.32f));

            // Sharp left accent fang + bottom blade hairline
            if (active)
            {
                DrawSlantedGradientH(dl, x0, stY, x0 + sc.S(3.5f), stY + tabH, tabSlant,
                    ColRGB(LerpRGB(accent, kAstralWhite, flashBoost * 0.5f), 1.0f),
                    ColRGB(accent, 0.95f));
                DrawFadeHairlineLR(dl, x0, x1 + tabSlant * 0.5f, stY + tabH, 1.4f, accent, 0.95f, 0.15f);
            }
            else
            {
                DrawFadeHairlineLR(dl, x0, x1, stY + tabH, 1.0f, kMutedSlate, 0.28f, 0.05f);
            }

            const float midY = stY + tabH * 0.5f;
            const float kSzF = tabFontSz * 0.85f;
            const ImVec2 nSz = tabFont->CalcTextSizeA(kSzF, FLT_MAX, 0.0f, keyNum);
            dl->AddText(tabFont, kSzF, ImVec2(x0 + padL + tabSlant * 0.35f, midY - nSz.y * 0.5f),
                ColRGB(active ? accent : kMutedSlate, active ? 1.0f : 0.48f), keyNum);

            const ImVec2 icoC(x0 + padL + keyW + tabSlant * 0.35f + sc.S(4.0f), midY);
            const ImU32 icoCol = ColRGB(active ? kAstralWhite : kMutedSlate, active ? 0.98f : 0.42f);
            if (speedIcon) DrawDualBladesIcon(dl, icoC, sc.S(7.5f), icoCol);
            else           DrawHeavySwordIcon(dl, icoC, sc.S(8.0f), icoCol);

            DrawTextShadow(dl, tabFont, tabFontSz,
                ImVec2(x0 + padL + keyW + icoW + tabSlant * 0.35f, midY - lsz.y * 0.5f),
                ColRGB(active ? kAstralWhite : kMutedSlate, active ? 1.0f : 0.46f),
                lbl, 0.80f, 1.0f);

            return w;
        };

        const float w1 = drawStanceBlade(colX, "1", Tr(TextId::StanceHeavy), !isSpeed, false, kAstralCyan);
        drawStanceBlade(colX + w1 + sc.S(10.0f), "2", Tr(TextId::StanceSpeed), isSpeed, true, kAstralGold);

        // -----------------------------------------------------------------
        // 3. Flash Counter Kinetic Ribbon (Razor-sharp converging slash bar)
        // -----------------------------------------------------------------
        if (hud.FlashCounterWindowRatio > 0.01f)
        {
            const float fcR  = std::clamp(hud.FlashCounterWindowRatio, 0.0f, 1.0f);
            const float cx   = sc.CenterX();
            const float fcY  = sc.Origin.y + sc.Size.y - sc.S(162.0f);
            const float fontSz = sc.F(23.0f, 17.0f);
            const float keyFontSz = sc.F(16.0f, 13.0f);
            ImFont* fFont = PickUIFont(fontSz);

            const char* title = Tr(TextId::FlashCounter);
            const ImVec2 tSz  = fFont->CalcTextSizeA(fontSz, FLT_MAX, 0.0f, title);
            const float kcW   = CalcKeycapWidth(atkKey.c_str(), keyFontSz);
            const float gap   = sc.S(12.0f);
            const float totW  = kcW + gap + tSz.x;
            const float halfSpan = std::max(totW * 0.62f, sc.S(160.0f));

            DrawSoftSmokeBand(dl, cx - halfSpan - sc.S(36.0f), fcY - sc.S(24.0f), cx + halfSpan + sc.S(36.0f), fcY + sc.S(24.0f), 0.72f, kObsidian);
            DrawGradientHairlineH(dl, cx - halfSpan, cx + halfSpan, fcY - sc.S(24.0f), 1.4f, kAstralCyan, 0.90f);

            const float startX = cx - totW * 0.5f;
            DrawKeycap(dl, ImVec2(startX, fcY - sc.S(13.0f)), atkKey.c_str(), keyFontSz, kAstralCyan, 1.0f, true);
            DrawTextWithHalo(
                dl, fFont, fontSz,
                ImVec2(startX + kcW + gap, fcY - tSz.y * 0.5f - sc.S(2.0f)),
                ColRGB(kAstralWhite, 1.0f), kAstralCyan, 0.45f, title);

            // Converging razor energy bar
            const float curHalf = halfSpan * fcR;
            const float barY = fcY + sc.S(20.0f);
            dl->AddRectFilled(ImVec2(cx - halfSpan, barY), ImVec2(cx + halfSpan, barY + sc.S(3.5f)), ColRGB(kObsidian, 0.80f));
            dl->AddRectFilledMultiColor(
                ImVec2(cx - curHalf, barY), ImVec2(cx, barY + sc.S(3.5f)),
                ColRGB(kAstralCyan, 0.65f), ColRGB(kAstralWhite, 1.0f),
                ColRGB(kAstralWhite, 1.0f), ColRGB(kAstralCyan, 0.65f));
            dl->AddRectFilledMultiColor(
                ImVec2(cx, barY), ImVec2(cx + curHalf, barY + sc.S(3.5f)),
                ColRGB(kAstralWhite, 1.0f), ColRGB(kAstralCyan, 0.65f),
                ColRGB(kAstralCyan, 0.65f), ColRGB(kAstralWhite, 1.0f));
        }
    }
} // namespace Game::UI
