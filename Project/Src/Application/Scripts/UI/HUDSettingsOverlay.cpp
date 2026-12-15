#include "Application/Scripts/UI/HUDSettingsOverlay.h"
#include "Application/Scripts/UI/HUDLocalization.h"
#include "Application/Scripts/UI/HUDMenuWidgets.h"
#include "Application/Scripts/UI/HUDPrimitives.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string>

namespace Game::UI
{
    namespace
    {
        struct SettingsOverlayState
        {
            int Tab = 0;
            int RowFocus = 0;
            int KeyCaptureIdx = -1;
            float KeyResetTimer = 0.0f;
            float SaveArmTimer = 0.0f;
            float SaveDoneTimer = 0.0f;
        };

        struct SettingsTabDrawContext
        {
            ImDrawList* DrawList = nullptr;
            const PlayHUDContext& PlayHUD;
            const HUDScaleContext& Scale;
            SettingsOverlayState& State;
            float OriginX = 0.0f;
            float StartY = 0.0f;
            float InnerW = 0.0f;
            float RowH = 0.0f;
            float RowGap = 0.0f;
            float RowFontSz = 0.0f;
            RGB Accent{};

            void PlayTick() const
            {
                if (PlayHUD.AudioPtr) PlayHUD.AudioPtr->PlaySE("ui_hover", 0.58f, 1.08f);
            }

            void SaveUserConfig() const
            {
                if (PlayHUD.UserConfigPtr) PlayHUD.UserConfigPtr->Save();
            }
        };

        void DrawGeneralSettingsTab(const SettingsTabDrawContext& ctx)
        {
            if (!ctx.PlayHUD.UserConfigPtr) return;
            auto& u = ctx.PlayHUD.UserConfigPtr->Data();
            float curY = ctx.StartY;
            bool hov = false;
            int delta = 0;

            const char* langDisp = (u.Language == GameLanguage::English) ? "English" : "日本語";
            if (DrawSettingCycleRow(ctx.DrawList, "##OptLang", Tr(TextId::OptLanguage), langDisp,
                    ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, ctx.State.RowFocus == 0, ctx.RowFontSz, delta, hov))
            {
                u.Language = (u.Language == GameLanguage::Japanese) ? GameLanguage::English : GameLanguage::Japanese;
                SetLanguage(u.Language);
                ctx.SaveUserConfig();
                if (ctx.PlayHUD.AudioPtr) ctx.PlayHUD.AudioPtr->PlaySE("ui_confirm", 0.70f, 1.05f);
            }
            if (hov) ctx.State.RowFocus = 0;
            curY += ctx.RowH + ctx.RowGap;

            const int sizeIdx = (u.HUDScale < 0.92f) ? 0 : ((u.HUDScale > 1.08f) ? 2 : 1);
            const char* sizeNames[3] = { Tr(TextId::OptSizeSmall), Tr(TextId::OptSizeNormal), Tr(TextId::OptSizeLarge) };
            if (DrawSettingCycleRow(ctx.DrawList, "##OptHudSz", Tr(TextId::OptHudSize), sizeNames[sizeIdx],
                    ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, ctx.State.RowFocus == 1, ctx.RowFontSz, delta, hov))
            {
                const int nextIdx = (sizeIdx + delta + 3) % 3;
                constexpr float kScales[3] = { 0.85f, 1.00f, 1.15f };
                u.HUDScale = kScales[nextIdx];
                ctx.SaveUserConfig();
                ctx.PlayTick();
            }
            if (hov) ctx.State.RowFocus = 1;
            curY += ctx.RowH + ctx.RowGap;

            if (DrawSettingToggleRow(ctx.DrawList, "##OptHints", Tr(TextId::OptControlHints), u.ShowControlHints,
                    ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, ctx.State.RowFocus == 2, ctx.RowFontSz, hov))
            {
                ctx.SaveUserConfig();
                ctx.PlayTick();
            }
            if (hov) ctx.State.RowFocus = 2;
        }

        void DrawAudioSettingsTab(const SettingsTabDrawContext& ctx)
        {
            if (!ctx.PlayHUD.AudioPtr) return;
            float curY = ctx.StartY;
            bool hov = false, deact = false;

            float master = ctx.PlayHUD.AudioPtr->GetMasterVolume();
            if (DrawSettingSliderRow(ctx.DrawList, "##MasterVol", Tr(TextId::OptMasterVol), master, 0.0f, 1.0f, 0.05f, "",
                    ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, true, ctx.State.RowFocus == 0, ctx.RowFontSz, hov, deact))
            {
                ctx.PlayHUD.AudioPtr->SetMasterVolume(master);
            }
            if (hov) ctx.State.RowFocus = 0;
            curY += ctx.RowH + ctx.RowGap;

            float bgm = ctx.PlayHUD.AudioPtr->GetBGMVolume();
            if (DrawSettingSliderRow(ctx.DrawList, "##BgmVol", Tr(TextId::OptBgmVol), bgm, 0.0f, 1.0f, 0.05f, "",
                    ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, true, ctx.State.RowFocus == 1, ctx.RowFontSz, hov, deact))
            {
                ctx.PlayHUD.AudioPtr->SetBGMVolume(bgm);
            }
            if (hov) ctx.State.RowFocus = 1;
            curY += ctx.RowH + ctx.RowGap;

            float se = ctx.PlayHUD.AudioPtr->GetSEVolume();
            if (DrawSettingSliderRow(ctx.DrawList, "##SeVol", Tr(TextId::OptSfxVol), se, 0.0f, 1.0f, 0.05f, "",
                    ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, true, ctx.State.RowFocus == 2, ctx.RowFontSz, hov, deact))
            {
                ctx.PlayHUD.AudioPtr->SetSEVolume(se);
            }
            if (deact) ctx.PlayHUD.AudioPtr->PlaySE("ui_confirm", 0.72f, 1.0f);
            if (hov) ctx.State.RowFocus = 2;
        }

        void DrawGraphicsSettingsTab(const SettingsTabDrawContext& ctx)
        {
            float curY = ctx.StartY;
            bool hov = false, deact = false;

            if (ctx.PlayHUD.WindowPtr)
            {
                bool fs = ctx.PlayHUD.WindowPtr->IsFullscreen();
                if (DrawSettingToggleRow(ctx.DrawList, "##OptFS", Tr(TextId::OptFullscreen), fs,
                        ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, ctx.State.RowFocus == 0, ctx.RowFontSz, hov))
                {
                    ctx.PlayHUD.WindowPtr->SetFullscreen(fs);
                    ctx.PlayTick();
                }
                if (hov) ctx.State.RowFocus = 0;
                curY += ctx.RowH + ctx.RowGap;
            }

            if (ctx.PlayHUD.PostProcessPtr)
            {
                auto& pp = ctx.PlayHUD.PostProcessPtr->GetSettings();
                if (DrawSettingToggleRow(ctx.DrawList, "##OptBloom", Tr(TextId::OptBloom), pp.BloomEnabled,
                        ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, ctx.State.RowFocus == 1, ctx.RowFontSz, hov))
                {
                    ctx.PlayTick();
                }
                if (hov) ctx.State.RowFocus = 1;
                curY += ctx.RowH + ctx.RowGap;

                DrawSettingSliderRow(ctx.DrawList, "##OptBloomPow", Tr(TextId::OptBloomPower), pp.BloomIntensity, 0.0f, 1.8f, 0.05f, "%.2f",
                    ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, false, ctx.State.RowFocus == 2, ctx.RowFontSz, hov, deact);
                if (hov) ctx.State.RowFocus = 2;
                curY += ctx.RowH + ctx.RowGap;

                if (DrawSettingToggleRow(ctx.DrawList, "##OptFXAA", Tr(TextId::OptAntiAlias), pp.FXAAEnabled,
                        ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, ctx.State.RowFocus == 3, ctx.RowFontSz, hov))
                {
                    ctx.PlayTick();
                }
                if (hov) ctx.State.RowFocus = 3;
            }
        }

        void DrawCameraSettingsTab(const SettingsTabDrawContext& ctx)
        {
            if (!ctx.PlayHUD.GameCameraPtr) return;
            float curY = ctx.StartY;
            bool hov = false, deact = false;

            float sens = ctx.PlayHUD.GameCameraPtr->SensitivityX * 1000.0f;
            if (DrawSettingSliderRow(ctx.DrawList, "##CamSens", Tr(TextId::OptCamSens), sens, 0.8f, 12.0f, 0.2f, "%.1f",
                    ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, false, ctx.State.RowFocus == 0, ctx.RowFontSz, hov, deact))
            {
                ctx.PlayHUD.GameCameraPtr->SensitivityX = sens * 0.001f;
                ctx.PlayHUD.GameCameraPtr->SensitivityY = sens * 0.00082f;
                if (ctx.PlayHUD.PlayerControlsPtr)
                {
                    ctx.PlayHUD.PlayerControlsPtr->Data().CameraSensitivity = sens;
                    ctx.PlayHUD.PlayerControlsPtr->Save();
                }
            }
            if (hov) ctx.State.RowFocus = 0;
            curY += ctx.RowH + ctx.RowGap;

            DrawSettingSliderRow(ctx.DrawList, "##CamFov", Tr(TextId::OptCamFov), ctx.PlayHUD.GameCameraPtr->BaseFOVDegrees, 48.0f, 80.0f, 1.0f, "%.0f",
                ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, false, ctx.State.RowFocus == 1, ctx.RowFontSz, hov, deact);
            if (hov) ctx.State.RowFocus = 1;
            curY += ctx.RowH + ctx.RowGap;

            if (DrawSettingToggleRow(ctx.DrawList, "##CamInvX", Tr(TextId::OptInvertX), ctx.PlayHUD.GameCameraPtr->InvertX,
                    ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, ctx.State.RowFocus == 2, ctx.RowFontSz, hov))
            {
                if (ctx.PlayHUD.PlayerControlsPtr)
                {
                    ctx.PlayHUD.PlayerControlsPtr->Data().InvertCameraX = ctx.PlayHUD.GameCameraPtr->InvertX;
                    ctx.PlayHUD.PlayerControlsPtr->Save();
                }
                ctx.PlayTick();
            }
            if (hov) ctx.State.RowFocus = 2;
            curY += ctx.RowH + ctx.RowGap;

            if (DrawSettingToggleRow(ctx.DrawList, "##CamInvY", Tr(TextId::OptInvertY), ctx.PlayHUD.GameCameraPtr->InvertY,
                    ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, ctx.State.RowFocus == 3, ctx.RowFontSz, hov))
            {
                if (ctx.PlayHUD.PlayerControlsPtr)
                {
                    ctx.PlayHUD.PlayerControlsPtr->Data().InvertCameraY = ctx.PlayHUD.GameCameraPtr->InvertY;
                    ctx.PlayHUD.PlayerControlsPtr->Save();
                }
                ctx.PlayTick();
            }
            if (hov) ctx.State.RowFocus = 3;
            curY += ctx.RowH + ctx.RowGap;

            if (DrawSettingToggleRow(ctx.DrawList, "##CamDynFov", Tr(TextId::OptDynamicFov), ctx.PlayHUD.GameCameraPtr->EnableDynamicFOV,
                    ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, ctx.State.RowFocus == 4, ctx.RowFontSz, hov))
            {
                ctx.PlayTick();
            }
            if (hov) ctx.State.RowFocus = 4;
        }

        void DrawControlsSettingsTab(const SettingsTabDrawContext& ctx)
        {
            if (!ctx.PlayHUD.PlayerControlsPtr) return;
            auto& ctrl = ctx.PlayHUD.PlayerControlsPtr->Data();
            float curY = ctx.StartY;
            bool hov = false;

            if (DrawSettingToggleRow(ctx.DrawList, "##OptAutoLock", Tr(TextId::OptAutoLock), ctrl.AutoSwitchLockOn,
                    ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.RowH, ctx.Accent, ctx.State.RowFocus == 0, ctx.RowFontSz, hov))
            {
                if (ctx.PlayHUD.AutoSwitchLockOnPtr) *ctx.PlayHUD.AutoSwitchLockOnPtr = ctrl.AutoSwitchLockOn;
                ctx.PlayHUD.PlayerControlsPtr->Save();
                ctx.PlayTick();
            }
            if (hov) ctx.State.RowFocus = 0;
            curY += ctx.RowH + ctx.Scale.S(12.0f);

            struct BindDef { TextId id; std::string* key; };
            BindDef binds[6] = {
                { TextId::BindAttack, &ctrl.LightAttack },
                { TextId::BindEvade,  &ctrl.Dodge       },
                { TextId::BindJump,   &ctrl.Jump        },
                { TextId::BindUlt,    &ctrl.Ultimate    },
                { TextId::BindLock,   &ctrl.LockOn      },
                { TextId::BindSprint, &ctrl.Sprint      }
            };

            if (ctx.State.KeyCaptureIdx >= 0 && ctx.State.KeyCaptureIdx < 6)
            {
                if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
                {
                    ctx.State.KeyCaptureIdx = -1;
                }
                else
                {
                    std::string pressed;
                    if (Engine::Serialization::PlayerControlsConfig::PollAnyPressedKeyName(pressed))
                    {
                        *binds[ctx.State.KeyCaptureIdx].key = pressed;
                        if (ctx.PlayHUD.InputPtr) ctx.PlayHUD.PlayerControlsPtr->ApplyToInput(*ctx.PlayHUD.InputPtr);
                        ctx.PlayHUD.PlayerControlsPtr->Save();
                        ctx.State.KeyCaptureIdx = -1;
                        if (ctx.PlayHUD.AudioPtr) ctx.PlayHUD.AudioPtr->PlaySE("ui_confirm", 0.68f, 1.12f);
                    }
                }
            }

            const float colGap  = ctx.Scale.S(12.0f);
            const float colW    = (ctx.InnerW - colGap) * 0.5f;
            const float bRowH   = ctx.Scale.S(38.0f);
            const float bFontSz = ctx.Scale.F(15.0f, 13.0f);
            ImFont* bf = PickUIFont(bFontSz);

            for (int bi = 0; bi < 6; ++bi)
            {
                const int col = bi % 2;
                const int row = bi / 2;
                const ImVec2 bp(ctx.OriginX + static_cast<float>(col) * (colW + colGap),
                                curY + static_cast<float>(row) * (bRowH + ctx.Scale.S(8.0f)));
                const ImVec2 bp1(bp.x + colW, bp.y + bRowH);

                ImGui::SetCursorScreenPos(bp);
                ImGui::PushID(5100 + bi);
                bool clicked = ImGui::InvisibleButton("##BindCell", ImVec2(colW, bRowH));
                const bool cellHov = ImGui::IsItemHovered();
                ImGui::PopID();

                const bool focused = (ctx.State.RowFocus == bi + 1);
                if (cellHov) ctx.State.RowFocus = bi + 1;
                if (!clicked && focused && ctx.State.KeyCaptureIdx < 0 &&
                    (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Space, false)))
                {
                    clicked = true;
                }

                const bool cap = (ctx.State.KeyCaptureIdx == bi);
                if (clicked)
                {
                    ctx.State.KeyCaptureIdx = cap ? -1 : bi;
                    ctx.PlayTick();
                }

                const bool hi = focused || cellHov || cap;
                ctx.DrawList->AddRectFilled(bp, bp1, ColRGB(cap ? kHotScarlet : (hi ? LerpRGB(kObsidian, ctx.Accent, 0.16f) : kObsidian), cap ? 0.28f : (hi ? 0.86f : 0.58f)), 0.0f);
                ctx.DrawList->AddRect(bp, bp1, ColRGB(cap ? kHotScarlet : ctx.Accent, hi ? 0.88f : 0.24f), 0.0f, 0, hi ? 1.3f : 1.0f);
                if (hi) ctx.DrawList->AddRectFilled(bp, ImVec2(bp.x + 2.5f, bp1.y), ColRGB(cap ? kHotScarlet : ctx.Accent, 0.98f));

                const char* lbl = Tr(binds[bi].id);
                const ImVec2 lsz = bf->CalcTextSizeA(bFontSz, FLT_MAX, 0.0f, lbl);
                DrawTextShadow(ctx.DrawList, bf, bFontSz, ImVec2(bp.x + ctx.Scale.S(12.0f), bp.y + (bRowH - lsz.y) * 0.5f), ColRGB(kAstralWhite, 0.96f), lbl, 0.72f, 1.0f);

                const std::string valStr = cap ? Tr(TextId::BindPressKey) : FormatKeyName(*binds[bi].key);
                const float kcSz = ctx.Scale.F(13.5f, 12.0f);
                const float kcW = CalcKeycapWidth(valStr.c_str(), kcSz);
                DrawKeycap(ctx.DrawList, ImVec2(bp1.x - kcW - ctx.Scale.S(10.0f), bp.y + (bRowH - ctx.Scale.S(24.0f)) * 0.5f),
                    valStr.c_str(), kcSz, cap ? kHotScarlet : ctx.Accent, 1.0f, cap);
            }

            curY += (bRowH + ctx.Scale.S(8.0f)) * 3.0f + ctx.Scale.S(8.0f);

            const char* resetLbl = (ctx.State.KeyResetTimer > 0.0f) ? Tr(TextId::MsgKeysReset) : Tr(TextId::BtnResetKeys);
            if (DrawSettingActionRow(ctx.DrawList, "##ResetKeys", resetLbl, ImVec2(ctx.OriginX, curY), ctx.InnerW, ctx.Scale.S(36.0f),
                    (ctx.State.KeyResetTimer > 0.0f) ? kVitalGreen : ctx.Accent, ctx.State.RowFocus == 7, ctx.State.KeyResetTimer > 0.0f, bFontSz, hov))
            {
                ctx.State.KeyCaptureIdx = -1;
                ctx.PlayHUD.PlayerControlsPtr->ResetToDefaults();
                const auto& def = ctx.PlayHUD.PlayerControlsPtr->Data();
                if (ctx.PlayHUD.InputPtr) ctx.PlayHUD.PlayerControlsPtr->ApplyToInput(*ctx.PlayHUD.InputPtr);
                if (ctx.PlayHUD.GameCameraPtr)
                {
                    ctx.PlayHUD.GameCameraPtr->SensitivityX = def.CameraSensitivity * 0.001f;
                    ctx.PlayHUD.GameCameraPtr->SensitivityY = def.CameraSensitivity * 0.00082f;
                    ctx.PlayHUD.GameCameraPtr->InvertX = def.InvertCameraX;
                    ctx.PlayHUD.GameCameraPtr->InvertY = def.InvertCameraY;
                }
                if (ctx.PlayHUD.AutoSwitchLockOnPtr) *ctx.PlayHUD.AutoSwitchLockOnPtr = def.AutoSwitchLockOn;
                ctx.PlayHUD.PlayerControlsPtr->Save();
                ctx.State.KeyResetTimer = 2.4f;
                if (ctx.PlayHUD.AudioPtr) ctx.PlayHUD.AudioPtr->PlaySE("ui_confirm", 0.72f, 1.05f);
            }
            if (hov) ctx.State.RowFocus = 7;
        }

        void DrawDataSettingsTab(const SettingsTabDrawContext& ctx)
        {
            if (!ctx.PlayHUD.BattleRecordMutPtr) return;
            bool hov = false;
            const bool armed = (ctx.State.SaveArmTimer > 0.0f);
            const char* lbl = (ctx.State.SaveDoneTimer > 0.0f)
                ? Tr(TextId::MsgSaveReset)
                : (armed ? Tr(TextId::BtnResetSaveConfirm) : Tr(TextId::BtnResetSave));
            const RGB btnCol = (ctx.State.SaveDoneTimer > 0.0f) ? kVitalGreen : (armed ? kHotScarlet : kBladeCrimson);

            if (DrawSettingActionRow(ctx.DrawList, "##ResetSave", lbl, ImVec2(ctx.OriginX, ctx.StartY), ctx.InnerW, ctx.Scale.S(46.0f),
                    btnCol, ctx.State.RowFocus == 0, armed || ctx.State.SaveDoneTimer > 0.0f, ctx.RowFontSz, hov))
            {
                if (!armed)
                {
                    ctx.State.SaveArmTimer = 4.0f;
                    ctx.State.SaveDoneTimer = 0.0f;
                    if (ctx.PlayHUD.AudioPtr) ctx.PlayHUD.AudioPtr->PlaySE("ui_hover", 0.70f, 0.85f);
                }
                else
                {
                    ctx.PlayHUD.BattleRecordMutPtr->ResetSaveData();
                    ctx.State.SaveArmTimer = 0.0f;
                    ctx.State.SaveDoneTimer = 2.6f;
                    if (ctx.PlayHUD.AudioPtr) ctx.PlayHUD.AudioPtr->PlaySE("ui_cancel", 0.80f, 0.90f);
                }
            }
            if (hov) ctx.State.RowFocus = 0;

            const float noteSz = ctx.Scale.F(13.5f, 12.0f);
            ImFont* nf = PickUIFont(noteSz);
            DrawTextShadow(ctx.DrawList, nf, noteSz, ImVec2(ctx.OriginX + ctx.Scale.S(6.0f), ctx.StartY + ctx.Scale.S(56.0f)),
                ColRGB(kMutedSlate, 0.90f), Tr(TextId::MsgSaveResetNote), 0.70f, 1.0f);
        }

        int GetTabItemCount(int tabIndex) noexcept
        {
            switch (tabIndex)
            {
            case 0: return 3;
            case 1: return 3;
            case 2: return 4;
            case 3: return 5;
            case 4: return 8;
            case 5: return 1;
            default: return 1;
            }
        }
    } // namespace

    void DrawSettingsOverlayUI(
        const PlayHUDContext& playHUD,
        const std::function<void(Game::GameFlowAction)>& actionCallback)
    {
        const HUDScaleContext sc = ResolveScaleContext(playHUD);
        const bool isTitle = (playHUD.FlowState == Game::GameFlowState::Title);
        const bool hasDataTab = isTitle && (playHUD.BattleRecordMutPtr != nullptr);

        static SettingsOverlayState s_state{};

        const float uiDt = std::clamp(ImGui::GetIO().DeltaTime, 0.0f, 0.05f);
        if (s_state.KeyResetTimer > 0.0f) s_state.KeyResetTimer = std::max(0.0f, s_state.KeyResetTimer - uiDt);
        if (s_state.SaveArmTimer  > 0.0f) s_state.SaveArmTimer  = std::max(0.0f, s_state.SaveArmTimer  - uiDt);
        if (s_state.SaveDoneTimer > 0.0f) s_state.SaveDoneTimer = std::max(0.0f, s_state.SaveDoneTimer - uiDt);

        const int tabCount = hasDataTab ? 6 : 5;
        if (s_state.Tab >= tabCount) { s_state.Tab = 0; s_state.RowFocus = 0; }

        const char* tabLabels[6] = {
            Tr(TextId::TabGeneral),
            Tr(TextId::TabAudio),
            Tr(TextId::TabGraphics),
            Tr(TextId::TabCamera),
            Tr(TextId::TabControls),
            Tr(TextId::TabData)
        };
        const RGB tabAccents[6] = {
            kAstralCyan, kWarmAmber, kSystemTeal, kIceCyan, kAstralGold, kBladeCrimson
        };

        if (s_state.KeyCaptureIdx < 0)
        {
            const int prevTab = s_state.Tab;
            if (ImGui::IsKeyPressed(ImGuiKey_E, false))      s_state.Tab = (s_state.Tab + 1) % tabCount;
            else if (ImGui::IsKeyPressed(ImGuiKey_Q, false)) s_state.Tab = (s_state.Tab + tabCount - 1) % tabCount;
            if (s_state.Tab != prevTab)
            {
                s_state.RowFocus = 0;
                if (playHUD.AudioPtr) playHUD.AudioPtr->PlaySE("ui_hover", 0.55f, 1.05f);
            }
        }

        const RGB accent = tabAccents[s_state.Tab];
        const float maxW = std::max(360.0f, sc.Size.x - sc.SafePadX * 2.0f);
        const float maxH = std::max(320.0f, sc.Size.y - sc.SafePadY * 2.0f);
        const float panelW = std::clamp(sc.S(680.0f), std::min(460.0f, maxW), maxW);
        const float panelH = std::clamp(sc.S(540.0f), std::min(420.0f, maxH), maxH);

        if (isTitle)
        {
            ImGui::SetNextWindowPos(
                ImVec2(sc.Origin.x + sc.Size.x * 0.055f, sc.CenterY()),
                ImGuiCond_Always, ImVec2(0.0f, 0.5f));
        }
        else
        {
            ImGui::SetNextWindowPos(
                ImVec2(sc.CenterX(), sc.CenterY()),
                ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        }
        ImGui::SetNextWindowSize(ImVec2(panelW, panelH), ImGuiCond_Always);

        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
            ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar;

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        if (ImGui::Begin("##SettingsTabbedOverlay", nullptr, flags))
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 w0 = ImGui::GetWindowPos();
            const ImVec2 wSz = ImGui::GetWindowSize();
            const ImVec2 w1(w0.x + wSz.x, w0.y + wSz.y);

            dl->AddRectFilledMultiColor(
                w0, w1,
                ColRGBA(0.025f, 0.038f, 0.065f, 0.94f),
                ColRGBA(0.018f, 0.028f, 0.050f, 0.90f),
                ColRGBA(0.015f, 0.022f, 0.042f, 0.94f),
                ColRGBA(0.022f, 0.034f, 0.058f, 0.95f));
            DrawGradientHairlineH(dl, w0.x, w1.x, w0.y, 1.8f, accent, 0.96f, 0.15f);
            DrawGradientHairlineH(dl, w0.x, w1.x, w1.y, 1.3f, kAstralCyan, 0.65f, 0.10f);
            DrawCornerBrackets(dl, w0, w1, sc.S(12.0f), ColRGB(kAstralWhite, 0.58f), 1.3f);

            const float padX = sc.S(26.0f);
            const float padY = sc.S(20.0f);
            const float innerW = wSz.x - padX * 2.0f;

            const float hdrSz = sc.F(26.0f, 19.0f);
            ImFont* hdrFont = PickUIFont(hdrSz);
            DrawTextShadow(dl, hdrFont, hdrSz, ImVec2(w0.x + padX, w0.y + padY), ColRGB(kAstralWhite, 1.0f), Tr(TextId::SettingsTitle), 0.80f, 1.3f);

            const float escFontSz = sc.F(13.0f, 12.0f);
            const float escW = CalcKeycapWidth("ESC", escFontSz);
            DrawKeycap(dl, ImVec2(w1.x - padX - escW, w0.y + padY + sc.S(4.0f)), "ESC", escFontSz, kMutedSlate, 0.90f, false);

            const float tabY = w0.y + padY + hdrSz + sc.S(14.0f);
            const float tabH = sc.S(36.0f);
            const int newTab = DrawSettingsTabBar(
                dl, ImVec2(w0.x + padX, tabY), innerW, tabH,
                tabLabels, tabCount, s_state.Tab, accent, sc.F(15.0f, 13.0f));
            if (newTab != s_state.Tab)
            {
                s_state.Tab = newTab;
                s_state.RowFocus = 0;
                s_state.KeyCaptureIdx = -1;
                if (playHUD.AudioPtr) playHUD.AudioPtr->PlaySE("ui_hover", 0.55f, 1.05f);
            }

            const int itemCount = GetTabItemCount(s_state.Tab);
            s_state.RowFocus = std::clamp(s_state.RowFocus, 0, itemCount - 1);

            if (s_state.KeyCaptureIdx < 0)
            {
                const int prevRow = s_state.RowFocus;
                if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, false) || ImGui::IsKeyPressed(ImGuiKey_S, false))
                    s_state.RowFocus = (s_state.RowFocus + 1) % itemCount;
                else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, false) || ImGui::IsKeyPressed(ImGuiKey_W, false))
                    s_state.RowFocus = (s_state.RowFocus + itemCount - 1) % itemCount;
                if (s_state.RowFocus != prevRow && playHUD.AudioPtr)
                    playHUD.AudioPtr->PlaySE("ui_hover", 0.45f, 1.0f);
            }

            SettingsTabDrawContext tabCtx{
                dl, playHUD, sc, s_state,
                w0.x + padX, tabY + tabH + sc.S(18.0f), innerW,
                sc.S(40.0f), sc.S(8.0f), sc.F(16.5f, 14.0f), accent
            };

            switch (s_state.Tab)
            {
            case 0: DrawGeneralSettingsTab(tabCtx);  break;
            case 1: DrawAudioSettingsTab(tabCtx);    break;
            case 2: DrawGraphicsSettingsTab(tabCtx); break;
            case 3: DrawCameraSettingsTab(tabCtx);   break;
            case 4: DrawControlsSettingsTab(tabCtx); break;
            case 5: if (hasDataTab) DrawDataSettingsTab(tabCtx); break;
            default: break;
            }

            const float footH = sc.S(44.0f);
            const float footY = w1.y - padY - footH;
            DrawFadeHairlineLR(dl, w0.x + padX, w1.x - padX, footY - sc.S(12.0f), 1.0f, kAstralWhite, 0.16f, 0.04f);

            const float hintSz = sc.F(13.0f, 12.0f);
            ImFont* hf = PickUIFont(hintSz);
            const ImVec2 hDim = hf->CalcTextSizeA(hintSz, FLT_MAX, 0.0f, Tr(TextId::SettingsKeyHint));
            DrawTextShadow(dl, hf, hintSz, ImVec2(w0.x + padX, footY + (footH - hDim.y) * 0.5f),
                ColRGB(kMutedSlate, 0.88f), Tr(TextId::SettingsKeyHint), 0.72f, 1.0f);

            const float closeW = sc.S(190.0f);
            bool closeHov = false;
            if (DrawUnifiedMenuButton(
                    dl, "##SettingsClose", Tr(TextId::BtnCloseSave),
                    ImVec2(w1.x - padX - closeW, footY), ImVec2(closeW, footH),
                    accent, 1.0f, false, 0.85f, playHUD.TotalTimeSec,
                    closeHov, MenuButtonStyle::Primary, true) && actionCallback)
            {
                tabCtx.SaveUserConfig();
                s_state.KeyCaptureIdx = -1;
                if (playHUD.AudioPtr) playHUD.AudioPtr->PlaySE("ui_cancel", 0.72f, 1.0f);
                actionCallback(Game::GameFlowAction::CloseSettings);
            }
        }
        ImGui::End();
        ImGui::PopStyleVar();
    }
} // namespace Game::UI
