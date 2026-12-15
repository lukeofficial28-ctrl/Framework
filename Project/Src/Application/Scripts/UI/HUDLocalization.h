#pragma once

#include "Application/Scripts/Stage/UserConfig.h"

#include <string>

namespace Game::UI
{
    enum class TextId
    {
        // Title Screen
        TitleTutorial,
        TitlePlay,
        TitlePlayLocked,
        TitleExBoss,
        TitleSettings,
        TitleExit,
        TitleLockedHint,
        TitleBestPrefix,
        TitleNoRecord,
        TitleStreaming,
        TitleKeyHint,
        TitleKeyHintEditor,

        // Combat HUD (Ultra-Clean Minimal)
        StanceHeavy,
        StanceSpeed,
        UltReady,
        PlungeShort,
        FlashCounter,
        BreakBadge,
        WeakBadge,
        EnragedBadge,
        NextArea,
        EnemiesLeft,

        // Optional Compact Control Hints
        HintAttack,
        HintEvade,
        HintJump,
        HintStance,
        HintLockOn,
        HintUlt,
        HintMenu,

        // Tutorial Steps (7 Steps — Short & Clear)
        TutLabel,
        TutCleared,
        TutStep1Title,
        TutStep1Action,
        TutStep2Title,
        TutStep2Action,
        TutStep3Title,
        TutStep3Action,
        TutStep4Title,
        TutStep4Action,
        TutStep5Title,
        TutStep5Action,
        TutStep6Title,
        TutStep6ActionDodge,
        TutStep6ActionCounter,
        TutStep7Title,
        TutStep7Action,

        // Pause Screen
        PauseTitle,
        PauseResume,
        PauseSettings,
        PauseRetry,
        PauseTitleMenu,
        PauseExit,
        PauseStatsHeader,
        PauseControlsHeader,
        PauseTime,
        PauseDefeated,
        PauseMaxCombo,
        PauseStance,
        PauseStanceHeavyDetail,
        PauseStanceSpeedDetail,
        PauseKeyHint,

        // Pause Controls Reference
        CtrlAttackDesc,
        CtrlStanceDesc,
        CtrlEvadeDesc,
        CtrlJumpDesc,
        CtrlLockDesc,
        CtrlUltDesc,

        // Settings Screen
        SettingsTitle,
        TabGeneral,
        TabAudio,
        TabGraphics,
        TabCamera,
        TabControls,
        TabData,

        OptLanguage,
        OptLangJa,
        OptLangEn,
        OptHudSize,
        OptSizeSmall,
        OptSizeNormal,
        OptSizeLarge,
        OptControlHints,

        OptMasterVol,
        OptBgmVol,
        OptSfxVol,

        OptFullscreen,
        OptBloom,
        OptBloomPower,
        OptAntiAlias,

        OptCamSens,
        OptCamFov,
        OptInvertX,
        OptInvertY,
        OptDynamicFov,

        OptAutoLock,
        BindAttack,
        BindEvade,
        BindJump,
        BindUlt,
        BindLock,
        BindSprint,
        BindPressKey,
        BtnResetKeys,
        MsgKeysReset,

        BtnResetSave,
        BtnResetSaveConfirm,
        MsgSaveReset,
        MsgSaveResetNote,

        StateOn,
        StateOff,
        BtnCloseSave,
        SettingsKeyHint,

        // Result / Game Over Screen (Minimal & Punchy)
        ResultClear,
        ResultTutorialClear,
        ResultExClear,
        ResultGameOver,
        ResultRank,
        ResultTime,
        ResultScore,
        ResultHits,
        ResultNoDamage,
        ResultNewRecord,
        ResultGameUnlocked,
        ResultExUnlocked,
        ResultPlayMain,
        ResultChallengeEx,
        ResultRetry,
        ResultTitle,
        ResultExit,

        Count
    };

    void SetLanguage(GameLanguage lang) noexcept;
    [[nodiscard]] GameLanguage GetLanguage() noexcept;

    [[nodiscard]] const char* Tr(TextId id) noexcept;
    [[nodiscard]] std::string FormatKeyName(const std::string& rawKey);
    [[nodiscard]] const char* LocalizeCallout(const std::string& rawText) noexcept;
    void LocalizeMissionBanner(
        const char* rawTitle,
        const char* rawSubtitle,
        std::string& outTitle,
        std::string& outSubtitle);
} // namespace Game::UI
