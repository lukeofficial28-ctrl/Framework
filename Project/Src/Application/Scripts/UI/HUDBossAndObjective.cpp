#include "Application/Scripts/UI/HUDCombatModules.h"
#include "Application/Scripts/UI/HUDLocalization.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace Game::UI
{
    namespace
    {
        std::string CleanBossDisplayName(const Engine::Scene::EntityRecord& boss)
        {
            const std::string& raw = !boss.Combat.DisplayLabel.empty() ? boss.Combat.DisplayLabel : boss.Name;
            const std::size_t colon = raw.find(':');
            if (colon != std::string::npos && colon + 1 < raw.size())
            {
                std::size_t s = colon + 1;
                while (s < raw.size() && raw[s] == ' ') ++s;
                return raw.substr(s);
            }
            return raw;
        }
    } // namespace

    void DrawBossAndObjectiveHUD(const CombatDrawArgs& args)
    {
        if (!args.World || !args.HUD || !args.DrawList) return;
        ImDrawList* dl = args.DrawList;
        const HUDScaleContext& sc = args.Scale;
        const PlayHUDContext& hud = *args.HUD;
        const float t = hud.TotalTimeSec;
        const float pulse = 0.5f + 0.5f * std::sin(t * 6.0f);

        // -----------------------------------------------------------------
        // 1. Top-Left Minimal Hostile Count Strip (Zero clutter, sharp obsidian blade)
        // -----------------------------------------------------------------
        if (!hud.IsPauseMenuOpen && !hud.IsSettingsMenuOpen && !hud.IsTutorialStageActive && !hud.IsExStageActive)
        {
            Engine::u32 aliveInArea = 0;
            for (const auto& e : args.World->GetEntities())
            {
                if (e.Active && e.Combat.IsAlive() && e.Combat.Team == Engine::Scene::CombatTeam::Enemy)
                {
                    ++aliveInArea;
                }
            }

            if (aliveInArea > 0)
            {
                const float x0 = sc.Origin.x + sc.SafePadX;
                const float y0 = sc.Origin.y + sc.SafePadY;
                const float fontSz = sc.F(19.0f, 15.0f);
                ImFont* numFont = PickNumericFont(fontSz);

                char cntBuf[24]{};
                std::snprintf(cntBuf, sizeof(cntBuf), "x %u", aliveInArea);
                const ImVec2 csz = numFont->CalcTextSizeA(fontSz, FLT_MAX, 0.0f, cntBuf);

                const float h = sc.S(32.0f);
                const float w = sc.S(42.0f) + csz.x + sc.S(16.0f);
                DrawSlantedGradientH(dl, x0, y0, x0 + w, y0 + h, sc.S(7.0f), ColRGB(kObsidian, 0.84f), ColRGB(kObsidian, 0.42f));
                DrawSlantedGradientH(dl, x0, y0, x0 + sc.S(3.5f), y0 + h, sc.S(7.0f), ColRGB(kBladeCrimson, 0.98f), ColRGB(kHotScarlet, 0.98f));
                DrawFadeHairlineLR(dl, x0, x0 + w + sc.S(6.0f), y0 + h, 1.1f, kBladeCrimson, 0.72f, 0.0f);

                DrawEnemyPipIcon(dl, ImVec2(x0 + sc.S(22.0f), y0 + h * 0.5f), sc.S(5.5f), ColRGB(kHotScarlet, 0.98f));
                DrawTextShadow(dl, numFont, fontSz, ImVec2(x0 + sc.S(38.0f), y0 + (h - csz.y) * 0.5f), ColRGB(kAstralWhite, 1.0f), cntBuf, 0.85f, 1.2f);
            }
        }

        // -----------------------------------------------------------------
        // 2. Top-Center Slot A: Sharp Tactical Tutorial Strip (0px edges + L-brackets)
        // -----------------------------------------------------------------
        const bool tutorialVisible = (hud.TutorialStepIndex >= 1 && hud.TutorialStepIndex <= hud.TutorialTotalSteps);
        float topCursorY = sc.Origin.y + sc.SafePadY;

        if (tutorialVisible)
        {
            const int step   = hud.TutorialStepIndex;
            const int total  = std::max(1, hud.TutorialTotalSteps);
            const bool flash = hud.TutorialStepClearedFlash;
            const RGB accent = flash ? kAstralGold : kAstralCyan;

            const std::string kAtk  = FormatKeyName((hud.PlayerControlsPtr && !hud.PlayerControlsPtr->Data().LightAttack.empty()) ? hud.PlayerControlsPtr->Data().LightAttack : "LMB");
            const std::string kEvd  = FormatKeyName((hud.PlayerControlsPtr && !hud.PlayerControlsPtr->Data().Dodge.empty())       ? hud.PlayerControlsPtr->Data().Dodge       : "LShift");
            const std::string kJmp  = FormatKeyName((hud.PlayerControlsPtr && !hud.PlayerControlsPtr->Data().Jump.empty())        ? hud.PlayerControlsPtr->Data().Jump        : "Space");
            const std::string kLock = FormatKeyName((hud.PlayerControlsPtr && !hud.PlayerControlsPtr->Data().LockOn.empty())      ? hud.PlayerControlsPtr->Data().LockOn      : "MMB");
            const std::string kUlt  = FormatKeyName((hud.PlayerControlsPtr && !hud.PlayerControlsPtr->Data().Ultimate.empty())    ? hud.PlayerControlsPtr->Data().Ultimate    : "R");

            TextId titleId = TextId::TutStep1Title;
            TextId subId   = TextId::TutStep1Action;
            std::vector<std::string> keys;
            std::string progressTag;

            switch (step)
            {
            case 1: titleId = TextId::TutStep1Title; subId = TextId::TutStep1Action; keys = { kLock, "Q" }; break;
            case 2: titleId = TextId::TutStep2Title; subId = TextId::TutStep2Action; keys = { kAtk };
                    progressTag = std::to_string(std::clamp(hud.TutorialComboProgress, 0, 4)) + " / 4"; break;
            case 3: titleId = TextId::TutStep3Title; subId = TextId::TutStep3Action; keys = { "1", "2" };
                    progressTag = std::string(hud.TutorialSwappedHeavy ? "1:OK  " : "1:--  ") +
                                  std::string(hud.TutorialSwappedSpeed ? "2:OK" : "2:--"); break;
            case 4: titleId = TextId::TutStep4Title; subId = TextId::TutStep4Action; keys = { kJmp, kAtk }; break;
            case 5: titleId = TextId::TutStep5Title; subId = TextId::TutStep5Action; keys = { kEvd, kAtk }; break;
            case 6: titleId = TextId::TutStep6Title;
                    subId = hud.TutorialJustDodgeDone ? TextId::TutStep6ActionCounter : TextId::TutStep6ActionDodge;
                    keys = hud.TutorialJustDodgeDone ? std::vector<std::string>{ kAtk } : std::vector<std::string>{ kEvd, kAtk }; break;
            case 7:
            default: titleId = TextId::TutStep7Title; subId = TextId::TutStep7Action; keys = { kUlt }; break;
            }

            const float cardW = std::min(sc.S(580.0f), sc.Size.x * 0.64f);
            const float cardH = sc.S(88.0f);
            const float cx    = sc.CenterX();
            const ImVec2 c0(cx - cardW * 0.5f, topCursorY);
            const ImVec2 c1(cx + cardW * 0.5f, topCursorY + cardH);

            DrawSoftSmokeBand(dl, c0.x - sc.S(30.0f), c0.y, c1.x + sc.S(30.0f), c1.y, 0.80f, kObsidian);
            if (flash)
                DrawSoftSmokeBand(dl, c0.x, c0.y + 1.0f, c1.x, c1.y - 1.0f, 0.22f, accent);
            DrawGradientHairlineH(dl, c0.x, c1.x, c0.y, 1.5f, accent, 0.92f);
            DrawGradientHairlineH(dl, c0.x, c1.x, c1.y, 1.2f, accent, 0.60f);
            DrawCornerBrackets(dl, c0, c1, sc.S(9.0f), ColRGB(accent, 0.85f), 1.3f);

            const float padX = sc.S(18.0f);
            char stepTag[24]{};
            std::snprintf(stepTag, sizeof(stepTag), "%d / %d", step, total);
            const float tagW = DrawStatusBadge(dl, ImVec2(c0.x + padX, c0.y + sc.S(10.0f)),
                flash ? Tr(TextId::TutCleared) : stepTag, sc.F(13.5f, 12.5f), accent, 1.0f);

            const float titleSz = sc.F(21.0f, 16.5f);
            ImFont* tFont = PickUIFont(titleSz);
            DrawTextShadow(dl, tFont, titleSz, ImVec2(c0.x + padX + tagW + sc.S(12.0f), c0.y + sc.S(8.0f)),
                ColRGB(kAstralWhite, 1.0f), Tr(titleId), 0.85f, 1.2f);

            if (!progressTag.empty())
            {
                const float prSz = sc.F(15.0f, 13.0f);
                ImFont* pFont = PickNumericFont(prSz);
                const ImVec2 psz = pFont->CalcTextSizeA(prSz, FLT_MAX, 0.0f, progressTag.c_str());
                DrawTextShadow(dl, pFont, prSz, ImVec2(c1.x - padX - psz.x, c0.y + sc.S(12.0f)),
                    ColRGB(kAstralGold, 0.98f), progressTag.c_str(), 0.82f, 1.0f);
            }

            float kx = c0.x + padX;
            const float ky = c0.y + sc.S(43.0f);
            const float kFontSz = sc.F(14.5f, 13.0f);
            const float arrowSz = sc.F(15.5f, 13.0f);
            ImFont* aFont = PickUIFont(arrowSz);

            for (std::size_t ki = 0; ki < keys.size(); ++ki)
            {
                if (ki > 0)
                {
                    const char* sep = (step == 1 || step == 3) ? "/" : ">";
                    const ImVec2 ssz = aFont->CalcTextSizeA(arrowSz, FLT_MAX, 0.0f, sep);
                    dl->AddText(aFont, arrowSz, ImVec2(kx + sc.S(4.0f), ky + sc.S(2.0f)), ColRGB(accent, 0.95f), sep);
                    kx += ssz.x + sc.S(10.0f);
                }
                kx += DrawKeycap(dl, ImVec2(kx, ky), keys[ki].c_str(), kFontSz, accent, 1.0f, flash || (step == 6 && hud.TutorialJustDodgeDone));
                kx += sc.S(6.0f);
            }

            const float actSz = sc.F(15.5f, 13.5f);
            ImFont* actFont = PickUIFont(actSz);
            DrawTextShadow(dl, actFont, actSz, ImVec2(kx + sc.S(8.0f), ky + sc.S(2.0f)),
                ColRGB(kIceCyan, 0.98f), Tr(subId), 0.82f, 1.0f);

            // Slanted 7-segment progress blades along bottom edge
            const float pipW = (cardW - padX * 2.0f - sc.S(6.0f) * static_cast<float>(total - 1)) / static_cast<float>(total);
            const float pipH = sc.S(3.5f);
            const float pipY = c1.y - sc.S(9.0f);
            for (int si = 1; si <= total; ++si)
            {
                const float px = c0.x + padX + static_cast<float>(si - 1) * (pipW + sc.S(6.0f));
                const bool done = (si < step);
                const bool cur  = (si == step);
                const RGB cL = done ? kAstralCyan : (cur ? kWarmAmber : kPlateDark);
                const RGB cR = done ? kIceCyan    : (cur ? kAstralGold : kObsidian);
                DrawSlantedGradientH(dl, px, pipY, px + pipW, pipY + pipH, sc.S(3.0f),
                    ColRGB(cL, done || cur ? 0.96f : 0.72f), ColRGB(cR, done || cur ? 1.0f : 0.72f));
            }

            topCursorY = c1.y + sc.S(14.0f);
        }

        // -----------------------------------------------------------------
        // 3. Top-Center Slot B: Cinematic Symmetric Blade Boss Bar (Sharp, Zero Essays!)
        // -----------------------------------------------------------------
        std::vector<const Engine::Scene::EntityRecord*> activeBosses;
        for (const auto& entity : args.World->GetEntities())
        {
            if (entity.Active && entity.Combat.Enabled && entity.Combat.IsBoss && !entity.Combat.IsDead &&
                entity.Combat.Team == Engine::Scene::CombatTeam::Enemy)
            {
                activeBosses.push_back(&entity);
            }
        }

        if (!activeBosses.empty())
        {
            const bool isTwin = (activeBosses.size() >= 2);
            const float singleW = isTwin
                ? std::min(sc.S(420.0f), sc.Size.x * 0.36f)
                : std::min(sc.S(660.0f), sc.Size.x * 0.54f);
            const float gap = sc.S(38.0f);
            const float totalW = static_cast<float>(activeBosses.size()) * singleW +
                                 static_cast<float>(activeBosses.size() - 1) * gap;
            const float startX = sc.CenterX() - totalW * 0.5f;
            const float hpH    = sc.S(13.0f);
            const float bevel  = sc.S(8.0f);
            const float subH   = sc.S(6.0f);

            for (std::size_t idx = 0; idx < activeBosses.size(); ++idx)
            {
                const auto* boss = activeBosses[idx];
                const float bx0 = startX + static_cast<float>(idx) * (singleW + gap);
                const float bx1 = bx0 + singleW;

                const RGB stateAccent = boss->Combat.IsShieldBroken ? kAstralCyan
                    : (boss->Combat.IsPoiseBroken ? kAstralGold
                    : (boss->Combat.IsEnraged ? kHotScarlet : kBladeCrimson));

                DrawSoftSmokeBand(dl, bx0 - sc.S(44.0f), topCursorY - sc.S(6.0f), bx1 + sc.S(44.0f), topCursorY + sc.S(58.0f), 0.62f, kObsidian);

                const std::string bossName = CleanBossDisplayName(*boss);
                const float nameSz = isTwin ? sc.F(18.0f, 15.0f) : sc.F(21.0f, 16.0f);
                ImFont* nameFont = PickUIFont(nameSz);
                DrawDiamondFilled(dl, ImVec2(bx0 + sc.S(5.0f), topCursorY + nameSz * 0.52f), sc.S(3.2f), ColRGB(stateAccent, 0.98f));
                DrawTextWithHalo(dl, nameFont, nameSz, ImVec2(bx0 + sc.S(16.0f), topCursorY),
                    ColRGB(kAstralWhite, 1.0f), stateAccent, boss->Combat.IsEnraged ? 0.30f : 0.14f, bossName.c_str());

                // Single concise status badge (only in special combat states)
                const float badgeFontSz = sc.F(13.0f, 12.0f);
                if (boss->Combat.IsShieldBroken)
                {
                    char buf[32]{};
                    std::snprintf(buf, sizeof(buf), "%s %.1fs", Tr(TextId::WeakBadge),
                        std::max(0.0f, boss->Combat.ShieldBrokenDuration - boss->Combat.ShieldBrokenTimer));
                    ImFont* bf = PickUIFont(badgeFontSz);
                    const float bw = bf->CalcTextSizeA(badgeFontSz, FLT_MAX, 0.0f, buf).x + std::max(9.0f, badgeFontSz * 0.60f) * 2.0f + 3.0f;
                    DrawStatusBadge(dl, ImVec2(bx1 - bw, topCursorY), buf, badgeFontSz, kAstralCyan, 1.0f);
                }
                else if (boss->Combat.IsPoiseBroken)
                {
                    const char* txt = Tr(TextId::BreakBadge);
                    ImFont* bf = PickUIFont(badgeFontSz);
                    const float bw = bf->CalcTextSizeA(badgeFontSz, FLT_MAX, 0.0f, txt).x + std::max(9.0f, badgeFontSz * 0.60f) * 2.0f + 3.0f;
                    DrawStatusBadge(dl, ImVec2(bx1 - bw, topCursorY), txt, badgeFontSz, kAstralGold, 1.0f);
                }
                else if (boss->Combat.IsEnraged)
                {
                    const char* txt = Tr(TextId::EnragedBadge);
                    ImFont* bf = PickUIFont(badgeFontSz);
                    const float bw = bf->CalcTextSizeA(badgeFontSz, FLT_MAX, 0.0f, txt).x + std::max(9.0f, badgeFontSz * 0.60f) * 2.0f + 3.0f;
                    DrawStatusBadge(dl, ImVec2(bx1 - bw, topCursorY), txt, badgeFontSz, kHotScarlet, 0.80f + 0.20f * pulse);
                }

                // Main Symmetrical Pointed Blade HP Gauge
                const float hpRatio = (boss->Combat.MaxHP > 0.0f)
                    ? std::clamp(boss->Combat.CurrentHP / boss->Combat.MaxHP, 0.0f, 1.0f) : 0.0f;
                auto& hpTrail = GetHUDAnimState().entityHpTrails[EntityKey(boss->Id)];
                hpTrail.Update(hpRatio, args.Dt, t, 0.28f, 1.25f);

                const float hpY = topCursorY + nameSz + sc.S(6.0f);
                // Flanking razor wing lines
                DrawFadeHairlineLR(dl, bx0 - sc.S(22.0f), bx0 - sc.S(4.0f), hpY + hpH * 0.5f, 1.3f, stateAccent, 0.0f, 0.82f);
                DrawFadeHairlineLR(dl, bx1 + sc.S(4.0f), bx1 + sc.S(22.0f), hpY + hpH * 0.5f, 1.3f, stateAccent, 0.82f, 0.0f);

                DrawSymmetricBladeBar(dl, bx0, hpY, bx1, hpY + hpH, bevel, ColRGB(kObsidian, 0.88f), ColRGB(kObsidian, 0.78f));
                if (hpTrail.trailRatio > hpRatio + 0.002f)
                {
                    DrawSymmetricBladeBar(dl, bx0, hpY, bx0 + singleW * hpTrail.trailRatio, hpY + hpH, bevel,
                        ColRGB(kWarmAmber, 0.88f), ColRGB(kAstralWhite, 0.96f));
                }
                if (hpRatio > 0.002f)
                {
                    const float fx1 = bx0 + singleW * hpRatio;
                    const RGB bL = boss->Combat.IsEnraged ? RGB{ 0.70f, 0.05f, 0.18f } : kDeepCrimson;
                    const RGB bR = boss->Combat.IsEnraged ? LerpRGB(kBladeCrimson, kHotScarlet, pulse) : kHotScarlet;
                    DrawSymmetricBladeBar(dl, bx0, hpY, fx1, hpY + hpH, bevel, ColRGB(bL, 0.98f), ColRGB(bR, 1.0f));
                    dl->AddLine(ImVec2(bx0 + bevel, hpY), ImVec2(fx1, hpY), ColRGB(kAstralWhite, 0.62f), 1.2f);
                    dl->AddLine(ImVec2(fx1, hpY), ImVec2(std::max(bx0, fx1 - bevel), hpY + hpH), ColRGB(kAstralWhite, 0.95f), 2.0f);
                }
                for (int s = 1; s < 4; ++s)
                {
                    const float sx = bx0 + singleW * (static_cast<float>(s) * 0.25f);
                    dl->AddLine(ImVec2(sx, hpY + 1.0f), ImVec2(sx - sc.S(4.0f), hpY + hpH - 1.0f), ColRGB(kObsidian, 0.72f), 1.4f);
                }
                DrawGradientHairlineH(dl, bx0 - sc.S(6.0f), bx1 + sc.S(6.0f), hpY + hpH + 1.5f, 1.0f, kAstralWhite, 0.36f, 0.0f);

                // Compact Shield or Poise Blade Bar directly beneath
                const float subY = hpY + hpH + sc.S(6.0f);
                const float subBevel = sc.S(4.5f);
                if (boss->Combat.MaxShieldHP > 0.0f)
                {
                    const float shMax = std::max(1.0f, boss->Combat.MaxShieldHP * (boss->Combat.IsEnraged ? boss->Combat.EnragedShieldMult : 1.0f));
                    const float shRatio = boss->Combat.IsShieldBroken
                        ? std::clamp(1.0f - (boss->Combat.ShieldBrokenTimer / std::max(0.1f, boss->Combat.ShieldBrokenDuration)), 0.0f, 1.0f)
                        : std::clamp(boss->Combat.CurrentShieldHP / shMax, 0.0f, 1.0f);
                    auto& shTrail = GetHUDAnimState().entityShieldTrails[EntityKey(boss->Id)];
                    shTrail.Update(shRatio, args.Dt, t, 0.18f, 1.6f);

                    DrawSymmetricBladeBar(dl, bx0, subY, bx1, subY + subH, subBevel, ColRGB(kObsidian, 0.84f), ColRGB(kObsidian, 0.72f));
                    if (!boss->Combat.IsShieldBroken && shTrail.trailRatio > shRatio + 0.002f)
                    {
                        DrawSymmetricBladeBar(dl, bx0, subY, bx0 + singleW * shTrail.trailRatio, subY + subH, subBevel,
                            ColRGB(kAstralWhite, 0.80f), ColRGB(kAstralWhite, 0.94f));
                    }
                    if (shRatio > 0.002f)
                    {
                        DrawSymmetricBladeBar(dl, bx0, subY, bx0 + singleW * shRatio, subY + subH, subBevel,
                            ColRGB(boss->Combat.IsShieldBroken ? kSystemTeal : kDeepAzure, 0.96f),
                            ColRGB(boss->Combat.IsShieldBroken ? kAstralWhite : kIceCyan, 1.0f));
                    }
                }
                else if (boss->Combat.MaxPoise > 0.0f)
                {
                    const float pRatio = boss->Combat.IsPoiseBroken
                        ? std::clamp(boss->Combat.PoiseBreakTimer / std::max(0.1f, hud.PoiseBreakDurationSec), 0.0f, 1.0f)
                        : std::clamp(boss->Combat.CurrentPoise / boss->Combat.MaxPoise, 0.0f, 1.0f);
                    DrawSymmetricBladeBar(dl, bx0, subY, bx1, subY + subH, subBevel, ColRGB(kObsidian, 0.82f), ColRGB(kObsidian, 0.70f));
                    if (pRatio > 0.002f)
                    {
                        DrawSymmetricBladeBar(dl, bx0, subY, bx0 + singleW * pRatio, subY + subH, subBevel,
                            ColRGB(boss->Combat.IsPoiseBroken ? kBladeCrimson : kWarmAmber, 0.95f),
                            ColRGB(boss->Combat.IsPoiseBroken ? kWarmAmber : kAstralGold, 1.0f));
                    }
                }
            }
            topCursorY += sc.S(64.0f);
        }

        // -----------------------------------------------------------------
        // 4. Brief Cinematic Area Banner
        // -----------------------------------------------------------------
        if (!tutorialVisible && hud.MissionBannerTimer > 0.0f &&
            hud.MissionBannerTitle && hud.MissionBannerTitle[0] != '\0')
        {
            std::string locTitle, locSub;
            LocalizeMissionBanner(hud.MissionBannerTitle, hud.MissionBannerSubtitle, locTitle, locSub);

            const float alpha = std::clamp(hud.MissionBannerTimer * 1.4f, 0.0f, 1.0f);
            const float cx = sc.CenterX();
            const float titleSz = sc.F(28.0f, 20.0f);
            const float subSz   = sc.F(15.5f, 13.0f);
            ImFont* tFont = PickUIFont(titleSz);
            ImFont* sFont = PickUIFont(subSz);

            const ImVec2 tsz = tFont->CalcTextSizeA(titleSz, FLT_MAX, 0.0f, locTitle.c_str());
            const ImVec2 ssz = locSub.empty() ? ImVec2(0.0f, 0.0f) : sFont->CalcTextSizeA(subSz, FLT_MAX, 0.0f, locSub.c_str());

            const float bw = std::max(sc.S(340.0f), std::max(tsz.x, ssz.x) + sc.S(90.0f));
            const float bh = locSub.empty() ? sc.S(50.0f) : sc.S(70.0f);
            const float y0 = topCursorY + sc.S(12.0f);

            DrawSoftSmokeBand(dl, cx - bw * 0.56f, y0, cx + bw * 0.56f, y0 + bh, 0.74f * alpha, kObsidian);
            DrawGradientHairlineH(dl, cx - bw * 0.5f, cx + bw * 0.5f, y0, 1.5f, kAstralCyan, 0.92f * alpha);
            DrawGradientHairlineH(dl, cx - bw * 0.5f, cx + bw * 0.5f, y0 + bh, 1.1f, kAstralCyan, 0.55f * alpha);
            DrawDiamondFilled(dl, ImVec2(cx, y0), sc.S(3.2f), ColRGB(kAstralWhite, alpha));

            DrawTextWithHalo(dl, tFont, titleSz, ImVec2(cx - tsz.x * 0.5f, y0 + sc.S(10.0f)),
                ColRGB(kAstralWhite, alpha), kAstralCyan, 0.25f, locTitle.c_str());
            if (!locSub.empty())
            {
                DrawTextShadow(dl, sFont, subSz, ImVec2(cx - ssz.x * 0.5f, y0 + sc.S(41.0f)),
                    ColRGB(kIceCyan, 0.94f * alpha), locSub.c_str(), 0.80f, 1.0f);
            }
        }
    }
} // namespace Game::UI
