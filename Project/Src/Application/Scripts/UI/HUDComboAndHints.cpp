#include "Application/Scripts/UI/HUDCombatModules.h"
#include "Application/Scripts/UI/HUDLocalization.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>

namespace Game::UI
{
    void DrawComboAndHintsHUD(const CombatDrawArgs& args)
    {
        if (!args.HUD || !args.DrawList) return;
        ImDrawList* dl = args.DrawList;
        const HUDScaleContext& sc = args.Scale;
        const PlayHUDContext& hud = *args.HUD;
        auto& anim = GetHUDAnimState();

        // -----------------------------------------------------------------
        // 1. Top-Right Kinetic Cyber-Blade Combo Counter (Zero clutter, sharp slash flash!)
        // -----------------------------------------------------------------
        if (hud.ComboCount > 0)
        {
            if (hud.ComboCount != anim.lastCombo)
            {
                if (hud.ComboCount > anim.lastCombo)
                {
                    anim.comboPop = 1.0f;
                    anim.comboSlash = 1.0f;
                }
                anim.lastCombo = hud.ComboCount;
            }
            anim.comboPop   = std::max(0.0f, anim.comboPop - args.Dt * 5.2f);
            anim.comboSlash = std::max(0.0f, anim.comboSlash - args.Dt * 4.4f);

            const char* rankLetter = "D";
            RGB tierPrimary = kAstralWhite;
            RGB tierAccent  = kAstralCyan;
            if (hud.ComboCount >= 30)      { rankLetter = "S"; tierPrimary = kAstralGold; tierAccent = kBladeCrimson; }
            else if (hud.ComboCount >= 18) { rankLetter = "A"; tierPrimary = kAstralGold; tierAccent = kAstralCyan; }
            else if (hud.ComboCount >= 10) { rankLetter = "B"; tierPrimary = kIceCyan;    tierAccent = kAstralViolet; }
            else if (hud.ComboCount >= 5)  { rankLetter = "C"; tierPrimary = kIceCyan;    tierAccent = kAstralCyan; }

            const float rightX = sc.Origin.x + sc.Size.x - sc.SafePadX;
            const float topY   = sc.Origin.y + sc.SafePadY + (hud.ShowEditorHintBadge ? sc.S(24.0f) : 0.0f);
            const float timerR = std::clamp(hud.ComboTimerRatio, 0.0f, 1.0f);

            DrawRightSmokeFade(dl, rightX - sc.S(220.0f), topY - sc.S(6.0f), rightX + sc.S(16.0f), topY + sc.S(76.0f), 0.52f, kObsidian);

            // Diagonal blade slash flash on every new hit!
            if (anim.comboSlash > 0.01f)
            {
                const float cy = topY + sc.S(30.0f);
                dl->AddLine(ImVec2(rightX - sc.S(180.0f), cy + sc.S(16.0f)), ImVec2(rightX + sc.S(8.0f), cy - sc.S(20.0f)),
                    ColRGB(tierAccent, anim.comboSlash * 0.78f), 2.2f);
                dl->AddLine(ImVec2(rightX - sc.S(155.0f), cy + sc.S(13.0f)), ImVec2(rightX + sc.S(4.0f), cy - sc.S(16.0f)),
                    ColRGB(kAstralWhite, anim.comboSlash * 0.92f), 1.0f);
            }

            char numBuf[16]{};
            std::snprintf(numBuf, sizeof(numBuf), "%u", hud.ComboCount);
            const float bounce = 1.0f + anim.comboPop * 0.30f;
            const float numSz  = sc.F(54.0f, 36.0f) * bounce;
            ImFont* numFont    = PickNumericFont(numSz);
            const ImVec2 nDim  = numFont->CalcTextSizeA(numSz, FLT_MAX, 0.0f, numBuf);

            const float hitsSz = sc.F(13.5f, 12.0f);
            ImFont* hFont      = PickNumericFont(hitsSz);
            const ImVec2 hDim  = hFont->CalcTextSizeA(hitsSz, FLT_MAX, 0.0f, "HITS");

            const float numX = rightX - hDim.x - sc.S(8.0f) - nDim.x;
            const float numY = topY + sc.S(26.0f) - nDim.y * 0.5f;

            // Sharp Double-Diamond Style Rank Emblem
            const float rkR = sc.S(20.0f);
            const ImVec2 rkC(numX - rkR - sc.S(14.0f), topY + sc.S(28.0f));
            DrawDiamondFilled(dl, rkC, rkR, ColRGB(kObsidian, 0.84f));
            DrawDiamondStroke(dl, rkC, rkR, ColRGB(tierAccent, 0.96f), sc.S(1.8f));
            DrawDiamondStroke(dl, rkC, rkR * 0.74f, ColRGB(tierPrimary, 0.45f), 1.0f);

            const float rkFontSz = sc.F(23.0f, 16.0f);
            ImFont* rkFont = PickNumericFont(rkFontSz);
            const ImVec2 rkDim = rkFont->CalcTextSizeA(rkFontSz, FLT_MAX, 0.0f, rankLetter);
            DrawTextWithHalo(
                dl, rkFont, rkFontSz,
                ImVec2(rkC.x - rkDim.x * 0.5f, rkC.y - rkDim.y * 0.5f),
                ColRGB(tierPrimary, 1.0f), tierAccent, 0.40f, rankLetter);

            DrawTextWithHalo(
                dl, numFont, numSz, ImVec2(numX, numY),
                ColRGB(tierPrimary, 1.0f), tierAccent, 0.30f + anim.comboPop * 0.38f, numBuf);

            DrawTextShadow(
                dl, hFont, hitsSz,
                ImVec2(rightX - hDim.x, topY + sc.S(30.0f)),
                ColRGB(kAstralWhite, 0.88f), "HITS", 0.80f, 1.0f);

            // Slanted razor decay bar directly beneath digits
            const float barW = sc.S(160.0f);
            const float barH = sc.S(4.5f);
            const float barY = topY + sc.S(58.0f);
            DrawSlantedGradientH(dl, rightX - barW, barY, rightX, barY + barH, sc.S(5.0f), ColRGB(kObsidian, 0.82f), ColRGB(kObsidian, 0.82f));
            if (timerR > 0.005f)
            {
                const float fillX0 = rightX - barW * timerR;
                DrawSlantedGradientH(dl, fillX0, barY, rightX, barY + barH, sc.S(5.0f), ColRGB(tierAccent, 0.85f), ColRGB(tierPrimary, 1.0f));
                DrawDiamondFilled(dl, ImVec2(fillX0 + sc.S(2.5f), barY + barH * 0.5f), sc.S(3.2f), ColRGB(kAstralWhite, 1.0f));
            }
        }
        else
        {
            anim.lastCombo = 0;
            anim.comboPop = 0.0f;
            anim.comboSlash = 0.0f;
        }

        // -----------------------------------------------------------------
        // 2. Optional Bottom-Right Compact Key Hints (OFF by default! Toggle in Settings)
        // -----------------------------------------------------------------
        const bool showHints = hud.UserConfigPtr ? hud.UserConfigPtr->Data().ShowControlHints : hud.ShowControlHints;
        if (showHints && !hud.IsPauseMenuOpen && !hud.IsSettingsMenuOpen)
        {
            const std::string kAtk  = FormatKeyName((hud.PlayerControlsPtr && !hud.PlayerControlsPtr->Data().LightAttack.empty()) ? hud.PlayerControlsPtr->Data().LightAttack : "LMB");
            const std::string kEvd  = FormatKeyName((hud.PlayerControlsPtr && !hud.PlayerControlsPtr->Data().Dodge.empty())       ? hud.PlayerControlsPtr->Data().Dodge       : "LShift");
            const std::string kLock = FormatKeyName((hud.PlayerControlsPtr && !hud.PlayerControlsPtr->Data().LockOn.empty())      ? hud.PlayerControlsPtr->Data().LockOn      : "MMB");

            struct MiniHint { std::string key; const char* lbl; };
            const MiniHint items[4] = {
                { kAtk,  Tr(TextId::HintAttack) },
                { kEvd,  Tr(TextId::HintEvade)  },
                { kLock, Tr(TextId::HintLockOn) },
                { "ESC", Tr(TextId::HintMenu)   }
            };

            const float fontSz = sc.F(13.5f, 12.0f);
            ImFont* f = PickUIFont(fontSz);
            const float gap = sc.S(14.0f);

            float totalW = 0.0f;
            float itemW[4]{};
            for (int i = 0; i < 4; ++i)
            {
                const float kw = CalcKeycapWidth(items[i].key.c_str(), fontSz);
                const float lw = f->CalcTextSizeA(fontSz, FLT_MAX, 0.0f, items[i].lbl).x;
                itemW[i] = kw + sc.S(6.0f) + lw;
                totalW += itemW[i] + (i > 0 ? gap : 0.0f);
            }

            const float rightX = sc.Origin.x + sc.Size.x - sc.SafePadX;
            const float botY   = sc.Origin.y + sc.Size.y - sc.SafePadY - sc.S(26.0f);
            float x = rightX - totalW;

            DrawRightSmokeFade(dl, x - sc.S(24.0f), botY - sc.S(6.0f), rightX + sc.S(12.0f), botY + sc.S(28.0f), 0.62f, kObsidian);
            DrawFadeHairlineLR(dl, x - sc.S(8.0f), rightX + sc.S(4.0f), botY + sc.S(28.0f), 1.0f, kAstralCyan, 0.05f, 0.45f);

            for (int i = 0; i < 4; ++i)
            {
                const float kw = DrawKeycap(dl, ImVec2(x, botY), items[i].key.c_str(), fontSz, kIceCyan, 0.92f, false);
                DrawTextShadow(dl, f, fontSz, ImVec2(x + kw + sc.S(6.0f), botY + sc.S(3.0f)), ColRGB(kAstralWhite, 0.88f), items[i].lbl, 0.78f, 1.0f);
                x += itemW[i] + gap;
            }
        }

        // -----------------------------------------------------------------
        // 3. Subtle Dev-Build Editor Badge (Hidden in Release)
        // -----------------------------------------------------------------
        if (hud.ShowEditorHintBadge && !hud.IsPauseMenuOpen && !hud.IsSettingsMenuOpen)
        {
            const char* hintTxt = "[TAB] EDITOR";
            const float hSz = sc.F(13.0f, 12.0f);
            ImFont* f = PickNumericFont(hSz);
            const ImVec2 dim = f->CalcTextSizeA(hSz, FLT_MAX, 0.0f, hintTxt);
            const float hx = sc.Origin.x + sc.Size.x - dim.x - sc.SafePadX;
            const float hy = sc.Origin.y + sc.S(10.0f);
            DrawTextShadow(dl, f, hSz, ImVec2(hx, hy), ColRGB(kIceCyan, 0.65f), hintTxt, 0.65f, 1.0f);

            if (hud.ActiveDebugFlagsText && hud.ActiveDebugFlagsText[0] != '\0')
            {
                char dbgBuf[96]{};
                std::snprintf(dbgBuf, sizeof(dbgBuf), "DEBUG // %s", hud.ActiveDebugFlagsText);
                const ImVec2 dsz = f->CalcTextSizeA(hSz, FLT_MAX, 0.0f, dbgBuf);
                DrawTextShadow(dl, f, hSz, ImVec2(sc.Origin.x + sc.Size.x - dsz.x - sc.SafePadX, hy + sc.S(16.0f)), ColRGB(kAstralGold, 0.95f), dbgBuf, 0.75f, 1.0f);
            }
        }
    }
} // namespace Game::UI
