#include "Application/Scripts/UI/HUDResultOverlay.h"
#include "Application/Scripts/UI/HUDLocalization.h"
#include "Application/Scripts/UI/HUDMenuWidgets.h"
#include "Application/Scripts/UI/HUDPrimitives.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace Game::UI
{
    void DrawResultOverlayUI(
        const PlayHUDContext& playHUD,
        const std::function<void(Game::GameFlowAction)>& actionCallback)
    {
        const HUDScaleContext sc = ResolveScaleContext(playHUD);
        const float dt = GetHUDAnimState().ComputeOverlayDt(playHUD.TotalTimeSec);
        const bool isDeath = (playHUD.FlowState == Game::GameFlowState::GameOver);

        ImDrawList* fg = ImGui::GetForegroundDrawList();
        fg->PushClipRect(sc.Origin, sc.Max(), true);

        const float cx      = sc.CenterX();
        const float bannerY = sc.Origin.y + sc.Size.y * playHUD.ResultBannerCenterY;

        // -----------------------------------------------------------------
        // 1. Clean Main Banner Heading (Zero Verbose English Subtitle!)
        // -----------------------------------------------------------------
        if (playHUD.ResultBannerAlpha > 0.01f)
        {
            const float ba = std::clamp(playHUD.ResultBannerAlpha, 0.0f, 1.0f);
            const TextId titleId = isDeath
                ? TextId::ResultGameOver
                : (playHUD.IsTutorialStageActive
                    ? TextId::ResultTutorialClear
                    : (playHUD.IsExStageActive ? TextId::ResultExClear : TextId::ResultClear));
            const char* mainTxt = Tr(titleId);
            const float mainSz  = std::clamp(sc.Size.y * 0.056f, 30.0f, 56.0f);
            ImFont* font = PickUIFont(mainSz);
            const ImVec2 dim = font->CalcTextSizeA(mainSz, FLT_MAX, 0.0f, mainTxt);
            const RGB halo = isDeath ? kBladeCrimson : kAstralCyan;

            DrawTextWithHalo(
                fg, font, mainSz,
                ImVec2(cx - dim.x * 0.5f, bannerY - dim.y * 0.5f),
                ColRGB(kAstralWhite, ba), halo, 0.36f, mainTxt);
        }

        // -----------------------------------------------------------------
        // 2. Minimal 3-Row Result Card (TIME / SCORE / HITS Only!)
        //    All breakdown tables, extra counts, and OK/NG condition essays removed!
        // -----------------------------------------------------------------
        if (playHUD.ResultTelemetryAlpha > 0.01f)
        {
            const float ta = std::clamp(playHUD.ResultTelemetryAlpha, 0.0f, 1.0f);
            const float ct = std::clamp(playHUD.ResultCountProgress, 0.0f, 1.0f);

            const float rawTime  = playHUD.BattleRecord ? playHUD.BattleRecord->GetBattleTime() : playHUD.BattleElapsedSeconds;
            const int   rawHits  = playHUD.BattleRecord ? playHUD.BattleRecord->GetHitTakenCount() : 0;
            const int   rawScore = playHUD.BattleRecord ? playHUD.BattleRecord->CalculateRankScore() : 0;
            const int   rawCombo = playHUD.BattleRecord ? playHUD.BattleRecord->GetMaxCombo() : static_cast<int>(playHUD.MaxCombo);

            const float dTime = rawTime * ct;
            const int mins = static_cast<int>(dTime) / 60;
            const int secs = static_cast<int>(dTime) % 60;
            const int cs   = static_cast<int>(std::fmod(dTime, 1.0f) * 100.0f);
            const int dScore = static_cast<int>(std::round(static_cast<float>(rawScore) * ct));
            const int dHits  = static_cast<int>(std::round(static_cast<float>(rawHits) * ct));
            const int dCombo = static_cast<int>(std::round(static_cast<float>(rawCombo) * ct));

            char timeBuf[32]{};
            char midBuf[32]{};
            char hitsBuf[32]{};
            std::snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d.%02d", mins, secs, cs);
            if (isDeath) std::snprintf(midBuf, sizeof(midBuf), "%d", dCombo);
            else         std::snprintf(midBuf, sizeof(midBuf), "%d", dScore);

            const bool noDamage = (!isDeath && rawHits == 0 && ct > 0.95f);
            if (noDamage) std::snprintf(hitsBuf, sizeof(hitsBuf), "%s", Tr(TextId::ResultNoDamage));
            else          std::snprintf(hitsBuf, sizeof(hitsBuf), "%d", dHits);

            struct Row { const char* label; const char* value; RGB valCol; bool useUiFont; };
            const Row rows[3] = {
                { Tr(TextId::ResultTime),  timeBuf, kAstralWhite, false },
                { isDeath ? Tr(TextId::PauseMaxCombo) : Tr(TextId::ResultScore), midBuf, isDeath ? kIceCyan : kAstralGold, false },
                { Tr(TextId::ResultHits),  hitsBuf, noDamage ? kAstralGold : (rawHits > 0 ? kHotScarlet : kAstralWhite), noDamage }
            };

            const float cardW = std::min(sc.S(420.0f), sc.Size.x * 0.42f);
            const float rowH  = sc.S(44.0f);
            const float padY  = sc.S(16.0f);
            const float cardH = padY * 2.0f + rowH * 3.0f;

            // Keep safely clear of right-side Hex Rank frame (at x = 0.855) and bottom letterbox
            const float cardX0 = isDeath ? (cx - cardW * 0.5f) : (cx - cardW * 0.54f);
            const float cardY0 = bannerY + sc.Size.y * 0.088f;
            const ImVec2 c0(cardX0, cardY0);
            const ImVec2 c1(cardX0 + cardW, cardY0 + cardH);

            const RGB cardAccent = isDeath ? kBladeCrimson : kAstralCyan;
            fg->AddRectFilledMultiColor(
                c0, c1,
                ColRGBA(0.025f, 0.038f, 0.065f, 0.88f * ta),
                ColRGBA(0.018f, 0.028f, 0.048f, 0.82f * ta),
                ColRGBA(0.015f, 0.022f, 0.040f, 0.88f * ta),
                ColRGBA(0.022f, 0.034f, 0.058f, 0.90f * ta));
            DrawGradientHairlineH(fg, c0.x, c1.x, c0.y, 1.6f, cardAccent, 0.92f * ta);
            DrawGradientHairlineH(fg, c0.x, c1.x, c1.y, 1.2f, cardAccent, 0.60f * ta);
            DrawCornerBrackets(fg, c0, c1, sc.S(10.0f), ColRGB(kAstralWhite, 0.65f * ta), 1.3f);

            const float padX   = sc.S(24.0f);
            const float lblSz  = sc.F(18.0f, 14.0f);
            const float valSz  = sc.F(26.0f, 18.0f);
            ImFont* lblFont    = PickUIFont(lblSz);

            for (int i = 0; i < 3; ++i)
            {
                const float ry = c0.y + padY + static_cast<float>(i) * rowH;
                const float midY = ry + rowH * 0.5f;
                const ImVec2 lsz = lblFont->CalcTextSizeA(lblSz, FLT_MAX, 0.0f, rows[i].label);
                DrawTextShadow(
                    fg, lblFont, lblSz,
                    ImVec2(c0.x + padX, midY - lsz.y * 0.5f),
                    ColRGB(kMutedSlate, 0.95f * ta), rows[i].label, 0.75f, 1.0f);

                const float vSz = rows[i].useUiFont ? sc.F(20.0f, 15.0f) : valSz;
                ImFont* vFont = rows[i].useUiFont ? PickUIFont(vSz) : PickNumericFont(vSz);
                const ImVec2 vsz = vFont->CalcTextSizeA(vSz, FLT_MAX, 0.0f, rows[i].value);
                DrawTextShadow(
                    fg, vFont, vSz,
                    ImVec2(c1.x - padX - vsz.x, midY - vsz.y * 0.5f),
                    ColRGB(rows[i].valCol, ta), rows[i].value, 0.82f, 1.3f);

                if (i < 2)
                {
                    DrawFadeHairlineLR(fg, c0.x + padX, c1.x - padX, ry + rowH, 1.0f, kAstralWhite, 0.16f * ta, 0.04f * ta);
                }
            }
        }

        // -----------------------------------------------------------------
        // 3. Large Crisp Rank Emblem inside GPU Hexagon + Short Unlock Badges
        // -----------------------------------------------------------------
        if (!isDeath && playHUD.ResultRankStamp > 0.05f)
        {
            const float ease = EaseOutCubic(playHUD.ResultRankStamp);
            const float scaleBounce = 1.55f + (1.0f - 1.55f) * ease;
            const float hexX = sc.Origin.x + sc.Size.x * playHUD.ResultHexCenterX;
            const float hexY = sc.Origin.y + sc.Size.y * (playHUD.ResultBannerCenterY + 0.135f);

            const Game::BattleRankGrade grade = playHUD.BattleRecord
                ? playHUD.BattleRecord->CalculateRank()
                : Game::BattleRankGrade::A;
            const char* rankStr = playHUD.BattleRecord ? playHUD.BattleRecord->GetRankString() : "A";

            RGB rRgb = kAstralCyan;
            if (grade == Game::BattleRankGrade::S)      rRgb = kAstralGold;
            else if (grade == Game::BattleRankGrade::B) rRgb = kAstralViolet;
            else if (grade == Game::BattleRankGrade::C) rRgb = { 0.84f, 0.90f, 0.96f };

            const float lblSz = sc.F(14.0f, 12.0f);
            ImFont* lFont = PickUIFont(lblSz);
            const char* rkLbl = Tr(TextId::ResultRank);
            const ImVec2 lsz = lFont->CalcTextSizeA(lblSz, FLT_MAX, 0.0f, rkLbl);
            DrawTextShadow(
                fg, lFont, lblSz,
                ImVec2(hexX - lsz.x * 0.5f, hexY - sc.Size.y * 0.068f),
                ColRGB(rRgb, 0.92f * ease), rkLbl, 0.78f, 1.0f);

            const float rankFontSz = std::clamp(sc.Size.y * 0.095f, 52.0f, 92.0f) * scaleBounce;
            ImFont* rFont = PickNumericFont(rankFontSz);
            const ImVec2 rSz = rFont->CalcTextSizeA(rankFontSz, FLT_MAX, 0.0f, rankStr);
            DrawTextWithHalo(
                fg, rFont, rankFontSz,
                ImVec2(hexX - rSz.x * 0.5f, hexY - rSz.y * 0.5f - sc.S(2.0f)),
                ColRGB(rRgb, ease), rRgb, 0.45f, rankStr);

            float badgeY = hexY + sc.Size.y * 0.105f;
            const float bFontSz = sc.F(14.0f, 12.5f);
            auto pushBadge = [&](const char* txt, const RGB& col)
            {
                ImFont* bf = PickUIFont(bFontSz);
                const float bw = bf->CalcTextSizeA(bFontSz, FLT_MAX, 0.0f, txt).x + std::max(8.0f, bFontSz * 0.55f) * 2.0f;
                const float bx = std::min(sc.Origin.x + sc.Size.x - bw - sc.SafePadX, hexX - bw * 0.5f);
                DrawStatusBadge(fg, ImVec2(bx, badgeY), txt, bFontSz, col, ease);
                badgeY += sc.S(30.0f);
            };

            if (playHUD.BattleRecord && playHUD.BattleRecord->WasLastClearNewRecord())
                pushBadge(Tr(TextId::ResultNewRecord), kAstralGold);
            if (playHUD.BattleRecord && playHUD.BattleRecord->WasGameJustUnlockedThisClear())
                pushBadge(Tr(TextId::ResultGameUnlocked), kIceCyan);
            if (playHUD.BattleRecord && playHUD.BattleRecord->WasExJustUnlockedThisClear())
                pushBadge(Tr(TextId::ResultExUnlocked), kHotScarlet);
        }

        fg->PopClipRect();

        // -----------------------------------------------------------------
        // 4. Unified Bottom Action Buttons
        // -----------------------------------------------------------------
        static int s_resFocus = 0;
        if (playHUD.ResultMenuAlpha <= 0.02f)
        {
            s_resFocus = 0;
        }
        if (playHUD.ResultMenuAlpha > 0.02f)
        {
            const bool offerGame = (!isDeath && playHUD.IsTutorialStageActive);
            const bool offerEx   = (!isDeath && !playHUD.IsTutorialStageActive && !playHUD.IsExStageActive && playHUD.IsExStageUnlocked);

            struct ResBtn { const char* id; const char* lbl; RGB accent; Game::GameFlowAction act; MenuButtonStyle style; };
            std::vector<ResBtn> btns;
            btns.reserve(4);
            if (offerGame)
                btns.push_back({ "##ResGame", Tr(TextId::ResultPlayMain), kWarmAmber, Game::GameFlowAction::StartGame, MenuButtonStyle::Primary });
            else if (offerEx)
                btns.push_back({ "##ResEx", Tr(TextId::ResultChallengeEx), kHotScarlet, Game::GameFlowAction::StartExGame, MenuButtonStyle::AccentEx });

            btns.push_back({ "##ResRetry", Tr(TextId::ResultRetry), kAstralCyan,   Game::GameFlowAction::RetryBattle,   MenuButtonStyle::Standard });
            btns.push_back({ "##ResTitle", Tr(TextId::ResultTitle), kSteelBlue,    Game::GameFlowAction::ReturnToTitle, MenuButtonStyle::Standard });
            btns.push_back({ "##ResExit",  Tr(TextId::ResultExit),  kBladeCrimson, Game::GameFlowAction::ExitGame,      MenuButtonStyle::Danger });

            const int btnCount = static_cast<int>(btns.size());
            s_resFocus = std::clamp(s_resFocus, 0, btnCount - 1);

            const float ma = std::clamp(playHUD.ResultMenuAlpha, 0.0f, 1.0f);
            const float btnW = sc.S(btnCount >= 4 ? 196.0f : 216.0f);
            const float btnH = sc.S(48.0f);
            const float gap  = sc.S(btnCount >= 4 ? 18.0f : 26.0f);
            const float totalW = btnW * static_cast<float>(btnCount) + gap * static_cast<float>(btnCount - 1);
            const float startX = cx - totalW * 0.5f;
            const float btnY   = sc.Origin.y + sc.Size.y * 0.885f + (1.0f - ma) * sc.S(24.0f);

            if (ma > 0.7f)
            {
                const int prev = s_resFocus;
                if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false) || ImGui::IsKeyPressed(ImGuiKey_D, false))
                    s_resFocus = (s_resFocus + 1) % btnCount;
                else if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false) || ImGui::IsKeyPressed(ImGuiKey_A, false))
                    s_resFocus = (s_resFocus + btnCount - 1) % btnCount;
                if (s_resFocus != prev && playHUD.AudioPtr)
                    playHUD.AudioPtr->PlaySE("ui_hover", 0.55f, 1.0f);
            }

            ImGui::SetNextWindowPos(ImVec2(startX - 12.0f, btnY - 10.0f));
            ImGui::SetNextWindowSize(ImVec2(totalW + 24.0f, btnH + 20.0f));
            const ImGuiWindowFlags barFlags =
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking;

            if (ImGui::Begin("##ResultBottomBar", nullptr, barFlags))
            {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                for (int i = 0; i < btnCount; ++i)
                {
                    const bool focused = (s_resFocus == i);
                    const std::size_t slot = static_cast<std::size_t>(std::min(i, 4));
                    auto& blend = GetHUDAnimState().resultHoverAnim[slot];
                    blend += ((focused ? 1.0f : 0.0f) - blend) * std::min(1.0f, dt * 15.0f);

                    const ImVec2 bPos(startX + static_cast<float>(i) * (btnW + gap), btnY);
                    bool hov = false;
                    const bool clicked = DrawUnifiedMenuButton(
                        dl, btns[i].id, btns[i].lbl, bPos, ImVec2(btnW, btnH),
                        btns[i].accent, ma, focused, blend, playHUD.TotalTimeSec,
                        hov, btns[i].style, true);

                    if (hov && s_resFocus != i)
                    {
                        s_resFocus = i;
                        if (playHUD.AudioPtr) playHUD.AudioPtr->PlaySE("ui_hover", 0.55f, 1.0f);
                    }
                    if (clicked && ma > 0.6f && actionCallback)
                    {
                        if (playHUD.AudioPtr) playHUD.AudioPtr->PlaySE("ui_confirm", 0.80f, 1.0f);
                        actionCallback(btns[i].act);
                    }
                }
                if (ma > 0.7f && actionCallback &&
                    (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false)))
                {
                    if (playHUD.AudioPtr) playHUD.AudioPtr->PlaySE("ui_confirm", 0.80f, 1.0f);
                    actionCallback(btns[s_resFocus].act);
                }
            }
            ImGui::End();
        }
    }
} // namespace Game::UI
