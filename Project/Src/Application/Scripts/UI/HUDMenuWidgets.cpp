#include "Application/Scripts/UI/HUDMenuWidgets.h"
#include "Application/Scripts/UI/HUDLocalization.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

namespace Game::UI
{
    // Unified Sharp Cyber-Blade Menu Strip (0px rounding, slanted blade geometry, crisp glow sweep)
    bool DrawUnifiedMenuButton(
        ImDrawList* dl,
        const char* id,
        const char* label,
        const ImVec2& basePos,
        const ImVec2& size,
        const RGB& accent,
        float alpha,
        bool isFocused,
        float focusBlend,
        float timeSec,
        bool& outHovered,
        MenuButtonStyle style,
        bool centered,
        const char* badgeText)
    {
        const bool isLocked = (style == MenuButtonStyle::Locked);
        const float hi = std::clamp(focusBlend, 0.0f, 1.0f);
        const float slideX = centered ? 0.0f : (hi * 12.0f);
        const ImVec2 p0(basePos.x + slideX, basePos.y);
        const ImVec2 p1(p0.x + size.x, p0.y + size.y);

        ImGui::SetCursorScreenPos(basePos);
        const bool clicked = ImGui::InvisibleButton(id, ImVec2(size.x + (centered ? 0.0f : 14.0f), size.y));
        outHovered = ImGui::IsItemHovered();

        const float itemA = isLocked ? (alpha * 0.54f) : alpha;
        const RGB effAcc  = isLocked ? kMutedSlate : accent;

        if (centered)
        {
            // Sharp double-chamfered blade bar (Result / Settings footer)
            const float bevel = std::clamp(size.y * 0.24f, 6.0f, 13.0f);
            DrawSymmetricBladeBar(
                dl, p0.x, p0.y, p1.x, p1.y, bevel,
                ColRGB(LerpRGB(kObsidian, effAcc, 0.10f + 0.18f * hi), (0.72f + 0.20f * hi) * itemA),
                ColRGB(LerpRGB(kObsidian, effAcc, 0.04f + 0.10f * hi), (0.64f + 0.22f * hi) * itemA));

            // Razor top & bottom glowing hairlines
            DrawGradientHairlineH(dl, p0.x + bevel, p1.x, p0.y, 1.2f + hi * 0.6f, effAcc, (0.32f + 0.68f * hi) * itemA);
            DrawGradientHairlineH(dl, p0.x, p1.x - bevel, p1.y, 1.2f + hi * 0.6f, effAcc, (0.32f + 0.68f * hi) * itemA);

            if (hi > 0.10f && !isLocked)
            {
                const float midY = (p0.y + p1.y) * 0.5f;
                DrawDiamondFilled(dl, ImVec2(p0.x + bevel + 10.0f, midY), 3.6f * hi, ColRGB(effAcc, hi * itemA));
                DrawDiamondFilled(dl, ImVec2(p1.x - bevel - 10.0f, midY), 3.6f * hi, ColRGB(effAcc, hi * itemA));
            }
        }
        else
        {
            // Slanted razor blade command strip (Title & Pause — pure EIDOLON // SEVER silhouette)
            const float slant = std::clamp(size.y * 0.22f, 7.0f, 12.0f);
            const float bgL = ((style == MenuButtonStyle::Primary || style == MenuButtonStyle::AccentEx) ? 0.58f : 0.36f) + 0.42f * hi;
            const float bgR = ((style == MenuButtonStyle::Primary || style == MenuButtonStyle::AccentEx) ? 0.22f : 0.06f) + 0.24f * hi;

            DrawSlantedGradientH(
                dl, p0.x, p0.y, p1.x, p1.y, slant,
                ColRGB(LerpRGB(kObsidian, effAcc, 0.08f + 0.18f * hi), bgL * itemA),
                ColRGB(kObsidian, bgR * itemA));

            // Diagonal light slash sweep across active blade
            if (hi > 0.18f && !isLocked)
            {
                const float sweep = std::fmod(timeSec * 0.90f, 2.0f);
                if (sweep < 1.0f)
                {
                    const float sx0 = p0.x + size.x * std::max(0.0f, sweep - 0.15f);
                    const float sx1 = p0.x + size.x * std::min(1.0f, sweep + 0.15f);
                    DrawSlantedGradientH(
                        dl, sx0, p0.y + 1.0f, sx1, p1.y - 1.0f, slant,
                        ColRGB(effAcc, 0.0f),
                        ColRGB(kAstralWhite, 0.16f * hi * itemA * (1.0f - sweep)));
                }
            }

            // Sharp slanted left edge fang bar
            const float barW = 3.0f + hi * 2.5f;
            DrawSlantedGradientH(
                dl, p0.x, p0.y, p0.x + barW, p1.y, slant,
                ColRGB(effAcc, (0.55f + 0.45f * hi) * itemA),
                ColRGB(LerpRGB(effAcc, kAstralWhite, hi * 0.55f), (0.55f + 0.45f * hi) * itemA));

            // Razor top & bottom fade hairlines
            if (hi > 0.05f || style == MenuButtonStyle::Primary || style == MenuButtonStyle::AccentEx)
            {
                DrawFadeHairlineLR(dl, p0.x + slant, p1.x + slant, p0.y, 1.0f + hi * 0.4f, effAcc, (0.28f + 0.65f * hi) * itemA, 0.0f);
            }
            DrawFadeHairlineLR(dl, p0.x, p1.x, p1.y, 1.0f + hi * 0.6f, LerpRGB(kMutedSlate, effAcc, 0.35f + 0.65f * hi), (0.30f + 0.68f * hi) * itemA, 0.0f);
        }

        // Crisp label typography
        const float fontSize = std::clamp(size.y * 0.42f, 16.0f, 23.0f);
        ImFont* font = PickUIFont(fontSize);
        const ImVec2 tsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label);
        const float textY = p0.y + (size.y - tsz.y) * 0.5f;
        const RGB textCol = isLocked
            ? kMutedSlate
            : LerpRGB(RGB{ 0.78f, 0.84f, 0.90f }, kAstralWhite, hi);

        if (centered)
        {
            const float textX = p0.x + (size.x - tsz.x) * 0.5f;
            DrawTextWithHalo(dl, font, fontSize, ImVec2(textX, textY), ColRGB(textCol, itemA), effAcc, hi * 0.25f, label);
        }
        else
        {
            float textX = p0.x + 24.0f;
            if (isLocked)
            {
                DrawLockIcon(dl, ImVec2(textX + 6.0f, p0.y + size.y * 0.5f), 7.5f, ColRGB(kMutedSlate, itemA));
                textX += 22.0f;
            }
            else if (isFocused)
            {
                DrawDiamondFilled(dl, ImVec2(p0.x - 10.0f, p0.y + size.y * 0.5f), 3.8f, ColRGB(effAcc, itemA));
            }
            DrawTextWithHalo(dl, font, fontSize, ImVec2(textX, textY), ColRGB(textCol, itemA), effAcc, hi * 0.24f, label);

            if (badgeText && badgeText[0] != '\0')
            {
                const float bSz = std::max(12.0f, fontSize * 0.62f);
                ImFont* bf = PickUIFont(bSz);
                const ImVec2 bDim = bf->CalcTextSizeA(bSz, FLT_MAX, 0.0f, badgeText);
                const float bw = bDim.x + 16.0f;
                const float bh = bDim.y + 4.0f;
                const float bx0 = p1.x - bw - 14.0f;
                const float by0 = p0.y + (size.y - bh) * 0.5f;
                DrawSlantedGradientH(dl, bx0, by0, bx0 + bw, by0 + bh, 4.0f,
                    ColRGB(effAcc, (isLocked ? 0.22f : 0.36f) * itemA),
                    ColRGB(kObsidian, 0.72f * itemA));
                dl->AddText(bf, bSz, ImVec2(bx0 + 9.0f, by0 + 2.0f), ColRGB(kAstralWhite, itemA), badgeText);
            }
        }

        return clicked;
    }

    // Sharp 0px Architectural Tab Bar (Slanted underline accent, zero rounded bubbles!)
    int DrawSettingsTabBar(
        ImDrawList* dl,
        const ImVec2& pos,
        float totalWidth,
        float height,
        const char* const* labels,
        int tabCount,
        int activeTab,
        const RGB& accent,
        float fontSize)
    {
        if (tabCount <= 0) return activeTab;
        int result = activeTab;
        const float gap = 4.0f;
        const float tabW = (totalWidth - gap * static_cast<float>(tabCount - 1)) / static_cast<float>(tabCount);
        ImFont* font = PickUIFont(fontSize);

        // Full base hairline under tabs
        DrawGradientHairlineH(dl, pos.x, pos.x + totalWidth, pos.y + height, 1.0f, kAstralWhite, 0.22f, 0.05f);

        for (int i = 0; i < tabCount; ++i)
        {
            const ImVec2 t0(pos.x + static_cast<float>(i) * (tabW + gap), pos.y);
            const ImVec2 t1(t0.x + tabW, t0.y + height);

            ImGui::SetCursorScreenPos(t0);
            ImGui::PushID(9000 + i);
            const bool clicked = ImGui::InvisibleButton("##Tab", ImVec2(tabW, height));
            const bool hovered = ImGui::IsItemHovered();
            ImGui::PopID();

            if (clicked) result = i;
            const bool active = (i == activeTab);

            if (active)
            {
                dl->AddRectFilledMultiColor(
                    t0, t1,
                    ColRGB(accent, 0.04f), ColRGB(accent, 0.04f),
                    ColRGB(accent, 0.24f), ColRGB(accent, 0.24f));
                dl->AddRectFilled(ImVec2(t0.x, t1.y - 2.5f), ImVec2(t1.x, t1.y), ColRGB(accent, 1.0f));
                DrawDiamondFilled(dl, ImVec2((t0.x + t1.x) * 0.5f, t1.y - 1.0f), 3.0f, ColRGB(kAstralWhite, 0.98f));
            }
            else if (hovered)
            {
                dl->AddRectFilled(t0, t1, ColRGB(kAstralWhite, 0.05f));
                dl->AddRectFilled(ImVec2(t0.x, t1.y - 1.5f), ImVec2(t1.x, t1.y), ColRGB(accent, 0.45f));
            }

            const ImVec2 tsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, labels[i]);
            const ImVec2 textPos(t0.x + (tabW - tsz.x) * 0.5f, t0.y + (height - tsz.y) * 0.5f - 1.0f);
            DrawTextShadow(
                dl, font, fontSize, textPos,
                ColRGB(active ? kAstralWhite : (hovered ? kIceCyan : kMutedSlate), 0.98f),
                labels[i], 0.78f, 1.0f);
        }
        return result;
    }

    // Sharp Slanted Cyber-Blade Toggle Switch (Zero iOS rounded pill!)
    bool DrawSettingToggleRow(
        ImDrawList* dl,
        const char* id,
        const char* label,
        bool& value,
        const ImVec2& pos,
        float rowWidth,
        float rowHeight,
        const RGB& accent,
        bool isFocused,
        float fontSize,
        bool& outHovered)
    {
        bool changed = false;
        const ImVec2 p1(pos.x + rowWidth, pos.y + rowHeight);

        ImGui::SetCursorScreenPos(pos);
        const bool clicked = ImGui::InvisibleButton(id, ImVec2(rowWidth, rowHeight));
        outHovered = ImGui::IsItemHovered();

        if (clicked)
        {
            value = !value;
            changed = true;
        }
        else if (isFocused &&
            (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false) || ImGui::IsKeyPressed(ImGuiKey_RightArrow, false) ||
             ImGui::IsKeyPressed(ImGuiKey_A, false) || ImGui::IsKeyPressed(ImGuiKey_D, false) ||
             ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false)))
        {
            value = !value;
            changed = true;
        }

        const bool hi = isFocused || outHovered;
        if (hi)
        {
            DrawLeftSmokeFade(dl, pos.x, pos.y, p1.x, p1.y, 0.22f, accent);
            dl->AddRectFilled(ImVec2(pos.x, pos.y + 3.0f), ImVec2(pos.x + 3.0f, p1.y - 3.0f), ColRGB(accent, 0.98f));
        }
        DrawFadeHairlineLR(dl, pos.x, p1.x, p1.y, 1.0f, hi ? accent : kMutedSlate, hi ? 0.36f : 0.14f, 0.0f);

        ImFont* font = PickUIFont(fontSize);
        const ImVec2 lsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label);
        DrawTextShadow(
            dl, font, fontSize,
            ImVec2(pos.x + 14.0f, pos.y + (rowHeight - lsz.y) * 0.5f),
            ColRGB(hi ? kAstralWhite : RGB{ 0.84f, 0.89f, 0.94f }, 0.98f),
            label, 0.76f, 1.0f);

        // Razor-sharp slanted blade switch
        const float swW   = 52.0f;
        const float swH   = 16.0f;
        const float slant = 6.0f;
        const float swX0  = p1.x - swW - 60.0f;
        const float swY0  = pos.y + (rowHeight - swH) * 0.5f;

        DrawSlantedGradientH(
            dl, swX0, swY0, swX0 + swW, swY0 + swH, slant,
            value ? ColRGB(kDeepAzure, 0.78f) : ColRGB(kObsidian, 0.88f),
            value ? ColRGB(accent, 0.82f)     : ColRGB(kPlateDark, 0.70f));

        const ImVec2 poly[4] = {
            ImVec2(swX0 + slant, swY0),
            ImVec2(swX0 + swW + slant, swY0),
            ImVec2(swX0 + swW, swY0 + swH),
            ImVec2(swX0, swY0 + swH)
        };
        dl->AddPolyline(poly, 4, ColRGB(value ? accent : kMutedSlate, hi ? 0.96f : 0.52f), ImDrawFlags_Closed, 1.2f);

        const float blkW = 22.0f;
        const float bx0  = value ? (swX0 + swW - blkW - 2.0f) : (swX0 + 2.0f);
        DrawSlantedGradientH(
            dl, bx0, swY0 + 2.0f, bx0 + blkW, swY0 + swH - 2.0f, slant * 0.75f,
            value ? ColRGB(kAstralWhite, 1.0f) : ColRGB(kMutedSlate, 0.75f),
            value ? ColRGB(kIceCyan, 0.98f)    : ColRGB(kMutedSlate, 0.55f));

        const char* stateTxt = value ? Tr(TextId::StateOn) : Tr(TextId::StateOff);
        const float stFontSz = std::max(13.0f, fontSize * 0.86f);
        ImFont* stFont = PickNumericFont(stFontSz);
        const ImVec2 stSz = stFont->CalcTextSizeA(stFontSz, FLT_MAX, 0.0f, stateTxt);
        dl->AddText(
            stFont, stFontSz,
            ImVec2(p1.x - 46.0f, pos.y + (rowHeight - stSz.y) * 0.5f),
            ColRGB(value ? accent : kMutedSlate, 0.98f),
            stateTxt);

        return changed;
    }

    // Sharp Precision Slider with Diamond Reticle Thumb (Zero round bubbles!)
    bool DrawSettingSliderRow(
        ImDrawList* dl,
        const char* id,
        const char* label,
        float& value,
        float minVal,
        float maxVal,
        float stepVal,
        const char* fmt,
        const ImVec2& pos,
        float rowWidth,
        float rowHeight,
        const RGB& accent,
        bool showAsPercent,
        bool isFocused,
        float fontSize,
        bool& outHovered,
        bool& outDeactivated)
    {
        bool changed = false;
        outDeactivated = false;
        const ImVec2 p1(pos.x + rowWidth, pos.y + rowHeight);

        ImGui::SetCursorScreenPos(pos);
        ImGui::InvisibleButton(id, ImVec2(rowWidth, rowHeight));
        outHovered = ImGui::IsItemHovered();
        const bool active = ImGui::IsItemActive();
        outDeactivated = ImGui::IsItemDeactivated();

        const float trackX0 = pos.x + rowWidth * 0.44f;
        const float trackX1 = p1.x - 76.0f;
        const float trackY  = pos.y + rowHeight * 0.5f;

        if (active || (outHovered && ImGui::IsMouseDown(ImGuiMouseButton_Left)))
        {
            const float mx = ImGui::GetMousePos().x;
            const float norm = std::clamp((mx - trackX0) / std::max(trackX1 - trackX0, 1.0f), 0.0f, 1.0f);
            const float newVal = minVal + (maxVal - minVal) * norm;
            if (std::abs(newVal - value) > 1e-4f)
            {
                value = newVal;
                changed = true;
            }
        }
        else if (isFocused)
        {
            const float step = (stepVal > 0.0f) ? stepVal : ((maxVal - minVal) * 0.05f);
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true) || ImGui::IsKeyPressed(ImGuiKey_A, true))
            {
                value = std::clamp(value - step, minVal, maxVal);
                changed = true;
                outDeactivated = true;
            }
            else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true) || ImGui::IsKeyPressed(ImGuiKey_D, true))
            {
                value = std::clamp(value + step, minVal, maxVal);
                changed = true;
                outDeactivated = true;
            }
        }

        const bool hi = isFocused || outHovered || active;
        if (hi)
        {
            DrawLeftSmokeFade(dl, pos.x, pos.y, p1.x, p1.y, 0.22f, accent);
            dl->AddRectFilled(ImVec2(pos.x, pos.y + 3.0f), ImVec2(pos.x + 3.0f, p1.y - 3.0f), ColRGB(accent, 0.98f));
        }
        DrawFadeHairlineLR(dl, pos.x, p1.x, p1.y, 1.0f, hi ? accent : kMutedSlate, hi ? 0.36f : 0.14f, 0.0f);

        ImFont* font = PickUIFont(fontSize);
        const ImVec2 lsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label);
        DrawTextShadow(
            dl, font, fontSize,
            ImVec2(pos.x + 14.0f, pos.y + (rowHeight - lsz.y) * 0.5f),
            ColRGB(hi ? kAstralWhite : RGB{ 0.84f, 0.89f, 0.94f }, 0.98f),
            label, 0.76f, 1.0f);

        const float ratio = std::clamp((value - minVal) / std::max(maxVal - minVal, 1e-5f), 0.0f, 1.0f);
        const float knobX = trackX0 + (trackX1 - trackX0) * ratio;

        // Precision calibration track + 25% ticks
        dl->AddRectFilled(ImVec2(trackX0, trackY - 1.5f), ImVec2(trackX1, trackY + 1.5f), ColRGB(kMutedSlate, 0.30f));
        for (int t = 0; t <= 4; ++t)
        {
            const float tx = trackX0 + (trackX1 - trackX0) * (static_cast<float>(t) * 0.25f);
            dl->AddLine(ImVec2(tx, trackY - 4.5f), ImVec2(tx, trackY + 4.5f), ColRGB(kMutedSlate, 0.28f), 1.0f);
        }
        if (knobX > trackX0 + 1.0f)
        {
            dl->AddRectFilledMultiColor(
                ImVec2(trackX0, trackY - 2.2f), ImVec2(knobX, trackY + 2.2f),
                ColRGB(accent, 0.55f), ColRGB(accent, 1.0f),
                ColRGB(accent, 1.0f), ColRGB(accent, 0.55f));
        }

        // Sharp Diamond Reticle Thumb
        const float dR = hi ? 7.0f : 5.5f;
        DrawDiamondFilled(dl, ImVec2(knobX, trackY), dR, ColRGB(kAstralWhite, 1.0f));
        DrawDiamondStroke(dl, ImVec2(knobX, trackY), dR + 1.5f, ColRGB(accent, 0.96f), 1.4f);

        char valBuf[32]{};
        if (showAsPercent)
            std::snprintf(valBuf, sizeof(valBuf), "%d%%", static_cast<int>(std::round(ratio * 100.0f)));
        else
            std::snprintf(valBuf, sizeof(valBuf), fmt, value);

        const float numSz = std::max(14.0f, fontSize * 0.90f);
        ImFont* numFont = PickNumericFont(numSz);
        const ImVec2 vsz = numFont->CalcTextSizeA(numSz, FLT_MAX, 0.0f, valBuf);
        DrawTextShadow(
            dl, numFont, numSz,
            ImVec2(p1.x - vsz.x - 14.0f, pos.y + (rowHeight - vsz.y) * 0.5f),
            ColRGB(hi ? kAstralWhite : kIceCyan, 0.98f),
            valBuf, 0.76f, 1.0f);

        return changed;
    }

    // Sharp Chamfered Option Selector ( ◀  日本語  ▶ )
    bool DrawSettingCycleRow(
        ImDrawList* dl,
        const char* id,
        const char* label,
        const char* currentOptionText,
        const ImVec2& pos,
        float rowWidth,
        float rowHeight,
        const RGB& accent,
        bool isFocused,
        float fontSize,
        int& outDelta,
        bool& outHovered)
    {
        outDelta = 0;
        const ImVec2 p1(pos.x + rowWidth, pos.y + rowHeight);

        const float ctrlW  = 196.0f;
        const float ctrlX0 = p1.x - ctrlW - 12.0f;
        const float arrowW = 34.0f;

        ImGui::SetCursorScreenPos(pos);
        const bool rowClicked = ImGui::InvisibleButton(id, ImVec2(rowWidth, rowHeight));
        outHovered = ImGui::IsItemHovered();

        if (rowClicked)
        {
            const float mx = ImGui::GetMousePos().x;
            outDelta = (mx >= ctrlX0 && mx < ctrlX0 + arrowW) ? -1 : +1;
        }
        else if (isFocused)
        {
            if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false) || ImGui::IsKeyPressed(ImGuiKey_A, false))
                outDelta = -1;
            else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false) || ImGui::IsKeyPressed(ImGuiKey_D, false) ||
                     ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false))
                outDelta = +1;
        }

        const bool hi = isFocused || outHovered;
        if (hi)
        {
            DrawLeftSmokeFade(dl, pos.x, pos.y, p1.x, p1.y, 0.22f, accent);
            dl->AddRectFilled(ImVec2(pos.x, pos.y + 3.0f), ImVec2(pos.x + 3.0f, p1.y - 3.0f), ColRGB(accent, 0.98f));
        }
        DrawFadeHairlineLR(dl, pos.x, p1.x, p1.y, 1.0f, hi ? accent : kMutedSlate, hi ? 0.36f : 0.14f, 0.0f);

        ImFont* font = PickUIFont(fontSize);
        const ImVec2 lsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label);
        DrawTextShadow(
            dl, font, fontSize,
            ImVec2(pos.x + 14.0f, pos.y + (rowHeight - lsz.y) * 0.5f),
            ColRGB(hi ? kAstralWhite : RGB{ 0.84f, 0.89f, 0.94f }, 0.98f),
            label, 0.76f, 1.0f);

        const ImVec2 b0(ctrlX0, pos.y + 5.0f);
        const ImVec2 b1(ctrlX0 + ctrlW, p1.y - 5.0f);
        DrawChamferPlate(dl, b0, b1, 6.0f, ColRGB(kObsidian, 0.86f), ColRGB(accent, hi ? 0.92f : 0.44f), 1.2f);

        const float midY = (b0.y + b1.y) * 0.5f;
        const ImU32 arrCol = ColRGB(hi ? accent : kMutedSlate, 0.95f);
        dl->AddLine(ImVec2(b0.x + 18.0f, midY - 5.0f), ImVec2(b0.x + 12.0f, midY), arrCol, 1.6f);
        dl->AddLine(ImVec2(b0.x + 12.0f, midY), ImVec2(b0.x + 18.0f, midY + 5.0f), arrCol, 1.6f);
        dl->AddLine(ImVec2(b1.x - 18.0f, midY - 5.0f), ImVec2(b1.x - 12.0f, midY), arrCol, 1.6f);
        dl->AddLine(ImVec2(b1.x - 12.0f, midY), ImVec2(b1.x - 18.0f, midY + 5.0f), arrCol, 1.6f);

        const ImVec2 osz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, currentOptionText);
        DrawTextShadow(
            dl, font, fontSize,
            ImVec2((b0.x + b1.x - osz.x) * 0.5f, midY - osz.y * 0.5f),
            ColRGB(kAstralWhite, 1.0f),
            currentOptionText, 0.76f, 1.0f);

        return outDelta != 0;
    }

    // Sharp 0px Action Button Row
    bool DrawSettingActionRow(
        ImDrawList* dl,
        const char* id,
        const char* label,
        const ImVec2& pos,
        float rowWidth,
        float rowHeight,
        const RGB& accent,
        bool isFocused,
        bool emphasized,
        float fontSize,
        bool& outHovered)
    {
        const ImVec2 p1(pos.x + rowWidth, pos.y + rowHeight);
        ImGui::SetCursorScreenPos(pos);
        bool clicked = ImGui::InvisibleButton(id, ImVec2(rowWidth, rowHeight));
        outHovered = ImGui::IsItemHovered();

        if (!clicked && isFocused &&
            (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false)))
        {
            clicked = true;
        }

        const bool hi = isFocused || outHovered || emphasized;
        DrawChamferPlate(
            dl, pos, p1, 7.0f,
            ColRGB(accent, emphasized ? 0.30f : (hi ? 0.20f : 0.08f)),
            ColRGB(accent, hi ? 0.95f : 0.48f), hi ? 1.5f : 1.1f);

        ImFont* font = PickUIFont(fontSize);
        const ImVec2 tsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label);
        DrawTextShadow(
            dl, font, fontSize,
            ImVec2(pos.x + (rowWidth - tsz.x) * 0.5f, pos.y + (rowHeight - tsz.y) * 0.5f),
            ColRGB(kAstralWhite, 0.98f),
            label, 0.78f, 1.0f);
        return clicked;
    }
} // namespace Game::UI
