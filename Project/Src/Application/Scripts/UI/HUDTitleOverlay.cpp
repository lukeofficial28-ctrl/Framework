#include "Application/Scripts/UI/HUDTitleOverlay.h"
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
    void DrawTitleForegroundUI(
        const PlayHUDContext& playHUD,
        const std::function<void(Game::GameFlowAction)>& actionCallback)
    {
        const HUDScaleContext sc = ResolveScaleContext(playHUD);
        const ImVec2 p0 = sc.Origin;
        const ImVec2 p1 = sc.Max();
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        bg->PushClipRect(p0, p1, true);

        const float dt = GetHUDAnimState().ComputeOverlayDt(playHUD.TotalTimeSec);
        const float transT    = std::clamp(playHUD.TitleTransitionProgress, 0.0f, 1.0f);
        const float introEase = EaseOutCubic(std::clamp(playHUD.FlowStateTimer / 0.80f, 0.0f, 1.0f));
        const float mainAlpha = (1.0f - transT) * introEase;

        static int s_focusIdx = -1;
        static bool s_lastTutCleared = false;
        static float s_lockedShakeTimer = 0.0f;
        static float s_lockedToastTimer = 0.0f;
        if (s_lockedShakeTimer > 0.0f) s_lockedShakeTimer = std::max(0.0f, s_lockedShakeTimer - dt);
        if (s_lockedToastTimer > 0.0f) s_lockedToastTimer = std::max(0.0f, s_lockedToastTimer - dt);

        const bool gameUnlocked = playHUD.IsTutorialCleared;
        const bool showExBtn    = playHUD.IsExStageUnlocked && gameUnlocked;

        struct TitleBtnDef
        {
            const char* id;
            const char* label;
            const char* badge;
            RGB accent;
            Game::GameFlowAction action;
            MenuButtonStyle style;
            int themeFocusId;
            bool locked;
        };

        std::vector<TitleBtnDef> defs;
        defs.reserve(5);
        defs.push_back({ "##BtnTutorial", Tr(TextId::TitleTutorial), nullptr, kAstralCyan, Game::GameFlowAction::StartTutorial,
                         gameUnlocked ? MenuButtonStyle::Standard : MenuButtonStyle::Primary, 1, false });
        defs.push_back({ "##BtnGame", Tr(TextId::TitlePlay), gameUnlocked ? nullptr : "LOCKED",
                         gameUnlocked ? kWarmAmber : kMutedSlate, Game::GameFlowAction::StartGame,
                         gameUnlocked ? MenuButtonStyle::Primary : MenuButtonStyle::Locked, 0, !gameUnlocked });
        if (showExBtn)
        {
            defs.push_back({ "##BtnExGame", Tr(TextId::TitleExBoss), "EX", kHotScarlet,
                             Game::GameFlowAction::StartExGame, MenuButtonStyle::AccentEx, 3, false });
        }
        defs.push_back({ "##BtnSettings", Tr(TextId::TitleSettings), nullptr, kSystemTeal,
                         Game::GameFlowAction::OpenSettings, MenuButtonStyle::Standard, 1, false });
        defs.push_back({ "##BtnExit", Tr(TextId::TitleExit), nullptr, kSteelBlue,
                         Game::GameFlowAction::ExitGame, MenuButtonStyle::Danger, 2, false });

        const int btnCount = static_cast<int>(defs.size());
        if (s_focusIdx < 0 || (gameUnlocked != s_lastTutCleared))
        {
            s_focusIdx = gameUnlocked ? 1 : 0;
        }
        s_lastTutCleared = gameUnlocked;
        if (s_focusIdx >= btnCount) s_focusIdx = 0;

        if (playHUD.OutTitleFocusIndex)
        {
            *playHUD.OutTitleFocusIndex = playHUD.IsSettingsMenuOpen
                ? 1
                : defs[static_cast<std::size_t>(s_focusIdx)].themeFocusId;
        }

        const RGB activeAccent = playHUD.IsSettingsMenuOpen
            ? kSystemTeal
            : defs[static_cast<std::size_t>(s_focusIdx)].accent;

        const float leftX = p0.x + sc.Size.x * 0.068f - (1.0f - introEase) * sc.S(36.0f);

        // Subtle vertical architectural guide rail on far left (signature EIDOLON silhouette)
        if (mainAlpha > 0.01f)
        {
            const float railX = p0.x + sc.Size.x * 0.042f;
            bg->AddLine(
                ImVec2(railX, p0.y + sc.Size.y * 0.14f),
                ImVec2(railX, p1.y - sc.Size.y * 0.14f),
                ColRGB(kAstralWhite, 0.12f * mainAlpha), 1.0f);
            DrawDiamondFilled(bg, ImVec2(railX, p0.y + sc.Size.y * 0.14f), 3.2f, ColRGB(activeAccent, 0.88f * mainAlpha));
            DrawDiamondFilled(bg, ImVec2(railX, p1.y - sc.Size.y * 0.14f), 3.2f, ColRGB(activeAccent, 0.52f * mainAlpha));
        }

        if (!playHUD.IsSettingsMenuOpen && mainAlpha > 0.01f)
        {
            // Clean High-Impact Title Logo (zero verbose eyebrow text!)
            const float logoY     = p0.y + sc.Size.y * 0.16f;
            const float titleSize = std::clamp(sc.Size.y * 0.068f, 38.0f, 72.0f);
            const float tracking  = std::clamp(titleSize * 0.16f, 5.0f, 11.0f);
            ImFont* logoFont = PickNumericFont(titleSize);

            DrawTrackedText(
                bg, logoFont, titleSize, ImVec2(leftX, logoY),
                ColRGB(kAstralWhite, mainAlpha), "EIDOLON", tracking, 0.90f,
                &activeAccent, 0.24f);

            const float subY  = logoY + titleSize + sc.S(4.0f);
            const float subSz = std::clamp(titleSize * 0.44f, 18.0f, 30.0f);
            ImFont* subFont   = PickNumericFont(subSz);
            DrawSlantedGradientH(
                bg, leftX + 2.0f, subY + 4.0f, leftX + sc.S(34.0f), subY + subSz - 4.0f, sc.S(8.0f),
                ColRGB(kBladeCrimson, mainAlpha), ColRGB(activeAccent, mainAlpha));
            DrawTrackedText(
                bg, subFont, subSz, ImVec2(leftX + sc.S(48.0f), subY),
                ColRGB(LerpRGB(kAstralWhite, activeAccent, 0.42f), mainAlpha),
                "// SEVER", sc.S(5.0f), 0.85f, &activeAccent, 0.26f);

            const float divY = subY + subSz + sc.S(16.0f);
            DrawFadeHairlineLR(bg, leftX, leftX + sc.S(380.0f), divY, 1.5f, activeAccent, 0.85f * mainAlpha, 0.0f);

            // Keyboard navigation
            if (transT <= 0.001f)
            {
                const int prev = s_focusIdx;
                if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, false) || ImGui::IsKeyPressed(ImGuiKey_S, false))
                    s_focusIdx = (s_focusIdx + 1) % btnCount;
                else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, false) || ImGui::IsKeyPressed(ImGuiKey_W, false))
                    s_focusIdx = (s_focusIdx + btnCount - 1) % btnCount;

                if (s_focusIdx != prev && playHUD.AudioPtr)
                    playHUD.AudioPtr->PlaySE("ui_hover", 0.55f, 1.0f);
            }

            const float maxBtnW = std::max(220.0f, sc.Size.x * 0.34f);
            const float btnW = std::clamp(sc.S(330.0f), 220.0f, maxBtnW);
            const float btnH = std::clamp(sc.S(showExBtn ? 48.0f : 54.0f), 38.0f, 56.0f);
            const float gap  = sc.S(10.0f);
            const float btnStartY = divY + sc.S(28.0f);

            ImGui::SetNextWindowPos(ImVec2(leftX - 18.0f, btnStartY - 8.0f));
            ImGui::SetNextWindowSize(ImVec2(btnW + sc.S(310.0f), (btnH + gap) * static_cast<float>(btnCount) + 20.0f));
            const ImGuiWindowFlags hostFlags =
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking;

            if (ImGui::Begin("##TitleButtonsHost", nullptr, hostFlags))
            {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                for (int i = 0; i < btnCount; ++i)
                {
                    const auto& d = defs[static_cast<std::size_t>(i)];
                    const bool focused = (s_focusIdx == i);
                    auto& blend = GetHUDAnimState().titleHoverAnim[static_cast<std::size_t>(std::min(i, 5))];
                    blend += ((focused ? 1.0f : 0.0f) - blend) * std::min(1.0f, dt * 14.0f);

                    const float shakeX = (d.locked && s_lockedShakeTimer > 0.0f)
                        ? (std::sin(s_lockedShakeTimer * 46.0f) * 8.0f * (s_lockedShakeTimer / 0.45f))
                        : 0.0f;
                    const ImVec2 bMin(leftX + shakeX, btnStartY + static_cast<float>(i) * (btnH + gap));
                    bool hovered = false;
                    const bool clicked = DrawUnifiedMenuButton(
                        dl, d.id, d.label, bMin, ImVec2(btnW, btnH),
                        d.accent, mainAlpha, focused, blend, playHUD.TotalTimeSec,
                        hovered, d.style, false, d.badge);

                    if (d.locked && s_lockedToastTimer > 0.0f)
                    {
                        const float tA = std::clamp(s_lockedToastTimer * 1.5f, 0.0f, 1.0f) * mainAlpha;
                        DrawStatusBadge(
                            dl, ImVec2(leftX + btnW + sc.S(18.0f), bMin.y + (btnH - sc.S(26.0f)) * 0.5f),
                            Tr(TextId::TitleLockedHint), sc.F(14.0f, 12.5f), kWarmAmber, tA);
                    }

                    if (hovered && s_focusIdx != i && transT <= 0.001f)
                    {
                        s_focusIdx = i;
                        if (playHUD.AudioPtr) playHUD.AudioPtr->PlaySE("ui_hover", 0.55f, 1.0f);
                    }
                    if (clicked && transT <= 0.001f && actionCallback)
                    {
                        if (d.locked)
                        {
                            s_lockedShakeTimer = 0.45f;
                            s_lockedToastTimer = 2.4f;
                            if (playHUD.AudioPtr) playHUD.AudioPtr->PlaySE("ui_cancel", 0.72f, 0.82f);
                        }
                        else
                        {
                            const bool isWarp = (d.action == Game::GameFlowAction::StartTutorial ||
                                                 d.action == Game::GameFlowAction::StartGame ||
                                                 d.action == Game::GameFlowAction::StartExGame);
                            if (!isWarp && playHUD.AudioPtr) playHUD.AudioPtr->PlaySE("ui_confirm", 0.75f, 1.0f);
                            actionCallback(d.action);
                        }
                    }
                }

                if (transT <= 0.001f && actionCallback &&
                    (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false)))
                {
                    const auto& fd = defs[static_cast<std::size_t>(s_focusIdx)];
                    if (fd.locked)
                    {
                        s_lockedShakeTimer = 0.45f;
                        s_lockedToastTimer = 2.4f;
                        if (playHUD.AudioPtr) playHUD.AudioPtr->PlaySE("ui_cancel", 0.72f, 0.82f);
                    }
                    else
                    {
                        const bool isWarp = (fd.action == Game::GameFlowAction::StartTutorial ||
                                             fd.action == Game::GameFlowAction::StartGame ||
                                             fd.action == Game::GameFlowAction::StartExGame);
                        if (!isWarp && playHUD.AudioPtr) playHUD.AudioPtr->PlaySE("ui_confirm", 0.75f, 1.0f);
                        actionCallback(fd.action);
                    }
                }
            }
            ImGui::End();
        }

        // Bottom-Left Minimal Best Record / Loading Pill
        if (mainAlpha > 0.01f && !playHUD.IsSettingsMenuOpen)
        {
            const auto focusedAct = defs[static_cast<std::size_t>(s_focusIdx)].action;
            char recBuf[96]{};
            RGB recAccent = kAstralCyan;

            if (playHUD.IsPreloading)
            {
                std::snprintf(recBuf, sizeof(recBuf), "%s  %d%%", Tr(TextId::TitleStreaming),
                    static_cast<int>(std::round(std::clamp(playHUD.PreloadProgress, 0.0f, 1.0f) * 100.0f)));
                recAccent = kWarmAmber;
            }
            else if (showExBtn && focusedAct == Game::GameFlowAction::StartExGame && playHUD.BattleRecord)
            {
                const auto& ex = playHUD.BattleRecord->GetExBestRecord();
                recAccent = kHotScarlet;
                if (ex.HasRecord)
                {
                    const int m = static_cast<int>(ex.BestTime) / 60;
                    const int s = static_cast<int>(ex.BestTime) % 60;
                    const int c = static_cast<int>(std::fmod(ex.BestTime, 1.0f) * 100.0f);
                    std::snprintf(recBuf, sizeof(recBuf), "EX %s   %s   %02d:%02d.%02d",
                        Tr(TextId::TitleBestPrefix), Game::BattleRecordSystem::RankToString(ex.BestRank), m, s, c);
                }
                else
                {
                    std::snprintf(recBuf, sizeof(recBuf), "EX   %s", Tr(TextId::TitleNoRecord));
                }
            }
            else if (playHUD.BattleRecord && playHUD.BattleRecord->GetBestRecord().HasRecord)
            {
                const auto& rec = playHUD.BattleRecord->GetBestRecord();
                const int m = static_cast<int>(rec.BestTime) / 60;
                const int s = static_cast<int>(rec.BestTime) % 60;
                const int c = static_cast<int>(std::fmod(rec.BestTime, 1.0f) * 100.0f);
                std::snprintf(recBuf, sizeof(recBuf), "%s   %s   %02d:%02d.%02d",
                    Tr(TextId::TitleBestPrefix), Game::BattleRecordSystem::RankToString(rec.BestRank), m, s, c);
                recAccent = kAstralGold;
            }
            else if (!gameUnlocked)
            {
                std::snprintf(recBuf, sizeof(recBuf), "%s", Tr(TextId::TitleLockedHint));
                recAccent = kWarmAmber;
            }

            if (recBuf[0] != '\0')
            {
                const float fSz = sc.F(15.0f, 13.0f);
                ImFont* f = PickUIFont(fSz);
                const ImVec2 tsz = f->CalcTextSizeA(fSz, FLT_MAX, 0.0f, recBuf);
                const float h = sc.S(38.0f);
                const float w = tsz.x + sc.S(34.0f);
                const ImVec2 b0(leftX, p1.y - sc.SafePadY - h);
                const ImVec2 b1(b0.x + w, b0.y + h);
                DrawLeftSmokeFade(bg, b0.x, b0.y, b1.x + sc.S(30.0f), b1.y, 0.70f * mainAlpha, kObsidian);
                bg->AddRectFilled(b0, ImVec2(b0.x + sc.S(3.5f), b1.y), ColRGB(recAccent, mainAlpha));
                DrawFadeHairlineLR(bg, b0.x, b1.x + sc.S(16.0f), b0.y, 1.1f, recAccent, 0.72f * mainAlpha, 0.0f);
                DrawTextShadow(bg, f, fSz, ImVec2(b0.x + sc.S(16.0f), b0.y + (h - tsz.y) * 0.5f), ColRGB(kAstralWhite, mainAlpha), recBuf, 0.85f, 1.0f);
            }

            // Bottom-Right Subtle Key Prompt
#if WITH_EDITOR
            const char* hint = Tr(TextId::TitleKeyHintEditor);
#else
            const char* hint = Tr(TextId::TitleKeyHint);
#endif
            const float hSz = sc.F(13.5f, 12.0f);
            ImFont* hf = PickUIFont(hSz);
            const ImVec2 hDim = hf->CalcTextSizeA(hSz, FLT_MAX, 0.0f, hint);
            DrawTextShadow(
                bg, hf, hSz,
                ImVec2(p1.x - hDim.x - sc.SafePadX, p1.y - sc.SafePadY - hDim.y),
                ColRGB(kMutedSlate, 0.85f * mainAlpha), hint, 0.75f, 1.0f);
        }

        bg->PopClipRect();
    }
} // namespace Game::UI
