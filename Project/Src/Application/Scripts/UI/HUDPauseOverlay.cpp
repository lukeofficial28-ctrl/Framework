#include "Application/Scripts/UI/HUDPauseOverlay.h"
#include "Application/Scripts/UI/HUDLocalization.h"
#include "Application/Scripts/UI/HUDMenuWidgets.h"
#include "Application/Scripts/UI/HUDPrimitives.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <string>

namespace Game::UI
{
    void DrawPauseOverlayUI(
        const PlayHUDContext& playHUD,
        const std::function<void(Game::GameFlowAction)>& actionCallback)
    {
        const HUDScaleContext sc = ResolveScaleContext(playHUD);
        const float dt = GetHUDAnimState().ComputeOverlayDt(playHUD.TotalTimeSec);
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        bg->PushClipRect(sc.Origin, sc.Max(), true);

        const float leftX = sc.Origin.x + sc.Size.x * 0.09f;
        const float topY  = sc.Origin.y + sc.Size.y * 0.16f;

        // Left vertical architectural guide rail
        bg->AddLine(
            ImVec2(leftX - sc.S(24.0f), sc.Origin.y + sc.Size.y * 0.13f),
            ImVec2(leftX - sc.S(24.0f), sc.Origin.y + sc.Size.y * 0.87f),
            ColRGB(kAstralCyan, 0.28f), 1.0f);
        DrawDiamondFilled(bg, ImVec2(leftX - sc.S(24.0f), sc.Origin.y + sc.Size.y * 0.13f), 3.4f, ColRGB(kAstralCyan, 0.95f));

        // Clean Heading
        const float titleSz = sc.F(42.0f, 28.0f);
        ImFont* titleFont = PickUIFont(titleSz);
        DrawTextWithHalo(
            bg, titleFont, titleSz, ImVec2(leftX, topY),
            ColRGB(kAstralWhite, 1.0f), kAstralCyan, 0.25f, Tr(TextId::PauseTitle));
        DrawFadeHairlineLR(bg, leftX, leftX + sc.S(300.0f), topY + titleSz + sc.S(10.0f), 1.6f, kAstralCyan, 0.85f, 0.0f);

        // -----------------------------------------------------------------
        // Left Column: Unified 5-Button Menu
        // -----------------------------------------------------------------
        struct PauseBtn
        {
            const char* id;
            const char* label;
            RGB accent;
            Game::GameFlowAction act;
            MenuButtonStyle style;
            bool isCancel;
        };
        const PauseBtn btns[5] = {
            { "##PResume", Tr(TextId::PauseResume),    kAstralCyan,   Game::GameFlowAction::ResumeGame,    MenuButtonStyle::Primary,  true  },
            { "##PSet",    Tr(TextId::PauseSettings),  kSystemTeal,   Game::GameFlowAction::OpenSettings,  MenuButtonStyle::Standard, false },
            { "##PRetry",  Tr(TextId::PauseRetry),     kWarmAmber,    Game::GameFlowAction::RetryBattle,   MenuButtonStyle::Standard, false },
            { "##PTitle",  Tr(TextId::PauseTitleMenu), kSteelBlue,    Game::GameFlowAction::ReturnToTitle, MenuButtonStyle::Standard, false },
            { "##PExit",   Tr(TextId::PauseExit),      kBladeCrimson, Game::GameFlowAction::ExitGame,      MenuButtonStyle::Danger,   false }
        };

        static int s_pauseFocus = 0;
        if (s_pauseFocus >= 5) s_pauseFocus = 0;
        const int prevFocus = s_pauseFocus;
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, false) || ImGui::IsKeyPressed(ImGuiKey_S, false))
            s_pauseFocus = (s_pauseFocus + 1) % 5;
        else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, false) || ImGui::IsKeyPressed(ImGuiKey_W, false))
            s_pauseFocus = (s_pauseFocus + 4) % 5;
        if (s_pauseFocus != prevFocus && playHUD.AudioPtr)
            playHUD.AudioPtr->PlaySE("ui_hover", 0.55f, 1.0f);

        const float maxBtnW = std::max(210.0f, sc.Size.x * 0.32f);
        const float btnW = std::clamp(sc.S(320.0f), 210.0f, maxBtnW);
        const float btnH = sc.S(52.0f);
        const float gap  = sc.S(10.0f);
        const float btnStartY = topY + titleSz + sc.S(30.0f);

        ImGui::SetNextWindowPos(ImVec2(leftX - 18.0f, btnStartY - 8.0f));
        ImGui::SetNextWindowSize(ImVec2(btnW + 44.0f, (btnH + gap) * 5.0f + 20.0f));
        const ImGuiWindowFlags hostFlags =
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking;

        if (ImGui::Begin("##PauseMenuHost", nullptr, hostFlags))
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            for (int i = 0; i < 5; ++i)
            {
                const bool focused = (s_pauseFocus == i);
                auto& blend = GetHUDAnimState().pauseHoverAnim[static_cast<std::size_t>(i)];
                blend += ((focused ? 1.0f : 0.0f) - blend) * std::min(1.0f, dt * 15.0f);

                const ImVec2 bPos(leftX, btnStartY + static_cast<float>(i) * (btnH + gap));
                bool hov = false;
                const bool clicked = DrawUnifiedMenuButton(
                    dl, btns[i].id, btns[i].label, bPos, ImVec2(btnW, btnH),
                    btns[i].accent, 1.0f, focused, blend, playHUD.TotalTimeSec,
                    hov, btns[i].style, false);

                if (hov && s_pauseFocus != i)
                {
                    s_pauseFocus = i;
                    if (playHUD.AudioPtr) playHUD.AudioPtr->PlaySE("ui_hover", 0.55f, 1.0f);
                }
                if (clicked && actionCallback)
                {
                    if (playHUD.AudioPtr) playHUD.AudioPtr->PlaySE(btns[i].isCancel ? "ui_cancel" : "ui_confirm", 0.75f, 1.0f);
                    actionCallback(btns[i].act);
                }
            }
            if (actionCallback && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false)))
            {
                const auto& sel = btns[s_pauseFocus];
                if (playHUD.AudioPtr) playHUD.AudioPtr->PlaySE(sel.isCancel ? "ui_cancel" : "ui_confirm", 0.75f, 1.0f);
                actionCallback(sel.act);
            }
        }
        ImGui::End();

        // -----------------------------------------------------------------
        // Right Column: Compact Status Card + Visual Keycap Controls Reference
        // -----------------------------------------------------------------
        const float rightX = sc.Origin.x + sc.Size.x * 0.52f;
        const float rightW = std::min(sc.S(520.0f), sc.Size.x * 0.40f);
        const float padX   = sc.S(20.0f);
        const float hdrSz  = sc.F(16.0f, 14.0f);
        const float bodySz = sc.F(15.5f, 13.5f);
        ImFont* hdrFont  = PickUIFont(hdrSz);
        ImFont* bodyFont = PickUIFont(bodySz);

        // Card 1: Current Mission Status (Sharp 0px Obsidian Glass + Hairline + L-Brackets)
        const float stY0 = btnStartY;
        const float stRowH = sc.S(34.0f);
        const float stCardH = sc.S(44.0f) + stRowH * 4.0f + sc.S(10.0f);
        const ImVec2 st0(rightX, stY0);
        const ImVec2 st1(rightX + rightW, stY0 + stCardH);
        bg->AddRectFilled(st0, st1, ColRGBA(0.022f, 0.034f, 0.058f, 0.84f), 0.0f);
        DrawGradientHairlineH(bg, st0.x, st1.x, st0.y, 1.4f, kAstralCyan, 0.85f);
        DrawCornerBrackets(bg, st0, st1, sc.S(9.0f), ColRGB(kAstralWhite, 0.45f), 1.2f);

        DrawTextShadow(bg, hdrFont, hdrSz, ImVec2(rightX + padX, stY0 + sc.S(12.0f)), ColRGB(kAstralCyan, 0.96f), Tr(TextId::PauseStatsHeader), 0.75f, 1.0f);

        const float rawTime = playHUD.BattleRecord ? playHUD.BattleRecord->GetBattleTime() : playHUD.BattleElapsedSeconds;
        char tBuf[32]{}, eBuf[32]{}, cBuf[32]{};
        std::snprintf(tBuf, sizeof(tBuf), "%02d:%02d", static_cast<int>(rawTime) / 60, static_cast<int>(rawTime) % 60);
        std::snprintf(eBuf, sizeof(eBuf), "%u / %u", playHUD.DefeatedEnemies, playHUD.TotalEnemies);
        std::snprintf(cBuf, sizeof(cBuf), "%u", playHUD.MaxCombo);
        const bool isSpeed = playHUD.EquippedWeaponId && (std::string(playHUD.EquippedWeaponId) == "weapon_dualblades");

        struct StatRow { const char* k; const char* v; RGB col; bool isNum; };
        const StatRow sRows[4] = {
            { Tr(TextId::PauseTime),     tBuf, kAstralWhite, true },
            { Tr(TextId::PauseDefeated), eBuf, kAstralWhite, true },
            { Tr(TextId::PauseMaxCombo), cBuf, kAstralGold,  true },
            { Tr(TextId::PauseStance),   isSpeed ? Tr(TextId::PauseStanceSpeedDetail) : Tr(TextId::PauseStanceHeavyDetail),
                                         isSpeed ? kAstralGold : kIceCyan, false }
        };

        for (int r = 0; r < 4; ++r)
        {
            const float ry = stY0 + sc.S(42.0f) + static_cast<float>(r) * stRowH;
            const ImVec2 ksz = bodyFont->CalcTextSizeA(bodySz, FLT_MAX, 0.0f, sRows[r].k);
            DrawTextShadow(bg, bodyFont, bodySz, ImVec2(rightX + padX, ry + (stRowH - ksz.y) * 0.5f), ColRGB(kMutedSlate, 0.92f), sRows[r].k, 0.72f, 1.0f);

            const float vSz = sRows[r].isNum ? sc.F(18.0f, 14.5f) : sc.F(14.5f, 13.0f);
            ImFont* vf = sRows[r].isNum ? PickNumericFont(vSz) : PickUIFont(vSz);
            const ImVec2 vsz = vf->CalcTextSizeA(vSz, FLT_MAX, 0.0f, sRows[r].v);
            DrawTextShadow(bg, vf, vSz, ImVec2(rightX + rightW - padX - vsz.x, ry + (stRowH - vsz.y) * 0.5f), ColRGB(sRows[r].col, 0.98f), sRows[r].v, 0.75f, 1.0f);

            if (r < 3)
                DrawFadeHairlineLR(bg, rightX + padX, rightX + rightW - padX, ry + stRowH, 1.0f, kAstralWhite, 0.12f, 0.02f);
        }

        // Card 2: Visual Keycap Controls Reference (Sharp 0px Obsidian Glass + Hairline + L-Brackets)
        const float ctY0 = stY0 + stCardH + sc.S(16.0f);
        const float ctRowH = sc.S(34.0f);
        const float ctCardH = sc.S(44.0f) + ctRowH * 6.0f + sc.S(10.0f);
        const ImVec2 ct0(rightX, ctY0);
        const ImVec2 ct1(rightX + rightW, ctY0 + ctCardH);
        bg->AddRectFilled(ct0, ct1, ColRGBA(0.022f, 0.034f, 0.058f, 0.84f), 0.0f);
        DrawGradientHairlineH(bg, ct0.x, ct1.x, ct0.y, 1.4f, kAstralGold, 0.85f);
        DrawCornerBrackets(bg, ct0, ct1, sc.S(9.0f), ColRGB(kAstralWhite, 0.45f), 1.2f);

        DrawTextShadow(bg, hdrFont, hdrSz, ImVec2(rightX + padX, ctY0 + sc.S(12.0f)), ColRGB(kAstralGold, 0.96f), Tr(TextId::PauseControlsHeader), 0.75f, 1.0f);

        const std::string kAtk  = FormatKeyName(playHUD.PlayerControlsPtr ? playHUD.PlayerControlsPtr->Data().LightAttack : "LMB");
        const std::string kEvd  = FormatKeyName(playHUD.PlayerControlsPtr ? playHUD.PlayerControlsPtr->Data().Dodge       : "LShift");
        const std::string kJmp  = FormatKeyName(playHUD.PlayerControlsPtr ? playHUD.PlayerControlsPtr->Data().Jump        : "Space");
        const std::string kLock = FormatKeyName(playHUD.PlayerControlsPtr ? playHUD.PlayerControlsPtr->Data().LockOn      : "MMB");
        const std::string kUlt  = FormatKeyName(playHUD.PlayerControlsPtr ? playHUD.PlayerControlsPtr->Data().Ultimate    : "R");

        struct CtrlRow { std::string key; const char* desc; };
        const CtrlRow cRows[6] = {
            { kAtk,      Tr(TextId::CtrlAttackDesc) },
            { "1 / 2",   Tr(TextId::CtrlStanceDesc) },
            { kEvd,      Tr(TextId::CtrlEvadeDesc)  },
            { kJmp,      Tr(TextId::CtrlJumpDesc)   },
            { kLock,     Tr(TextId::CtrlLockDesc)   },
            { kUlt,      Tr(TextId::CtrlUltDesc)    }
        };

        const float kcFontSz = sc.F(13.0f, 12.0f);
        const float descSz   = sc.F(14.5f, 13.0f);
        ImFont* df = PickUIFont(descSz);
        const float descX = rightX + padX + sc.S(118.0f);

        for (int ci = 0; ci < 6; ++ci)
        {
            const float cy = ctY0 + sc.S(42.0f) + static_cast<float>(ci) * ctRowH;
            DrawKeycap(bg, ImVec2(rightX + padX, cy + sc.S(4.0f)), cRows[ci].key.c_str(), kcFontSz, kIceCyan, 0.96f, false);
            const ImVec2 dsz = df->CalcTextSizeA(descSz, FLT_MAX, 0.0f, cRows[ci].desc);
            DrawTextShadow(bg, df, descSz, ImVec2(descX, cy + (ctRowH - dsz.y) * 0.5f), ColRGB(kAstralWhite, 0.92f), cRows[ci].desc, 0.72f, 1.0f);
        }

        // Bottom-right hint
        const float hintSz = sc.F(13.5f, 12.0f);
        ImFont* hf = PickUIFont(hintSz);
        const char* pHint = Tr(TextId::PauseKeyHint);
        const ImVec2 hDim = hf->CalcTextSizeA(hintSz, FLT_MAX, 0.0f, pHint);
        DrawTextShadow(
            bg, hf, hintSz,
            ImVec2(sc.Origin.x + sc.Size.x - hDim.x - sc.SafePadX, sc.Origin.y + sc.Size.y - sc.SafePadY - hDim.y),
            ColRGB(kMutedSlate, 0.85f), pHint, 0.72f, 1.0f);

        bg->PopClipRect();
    }
} // namespace Game::UI
