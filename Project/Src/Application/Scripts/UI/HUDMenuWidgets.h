#pragma once

#include "Application/Scripts/UI/HUDPrimitives.h"

namespace Game::UI
{
    enum class MenuButtonStyle
    {
        Standard = 0,
        Primary,
        AccentEx,
        Danger,
        Locked
    };

    // Unified, high-clarity menu button shared across Title, Pause, Result & Settings.
    // Same clean silhouette everywhere; role distinguished by accent bar, badge & brightness.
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
        MenuButtonStyle style = MenuButtonStyle::Standard,
        bool centered = false,
        const char* badgeText = nullptr);

    // Clean horizontal tab bar for Settings screen
    int DrawSettingsTabBar(
        ImDrawList* dl,
        const ImVec2& pos,
        float totalWidth,
        float height,
        const char* const* labels,
        int tabCount,
        int activeTab,
        const RGB& accent,
        float fontSize);

    // Keyboard & Mouse friendly setting rows (supports focus highlight + A/D or Left/Right adjustment)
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
        bool& outHovered);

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
        bool& outDeactivated);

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
        int& outDelta, // -1 (prev), +1 (next), 0 (none)
        bool& outHovered);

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
        bool& outHovered);
} // namespace Game::UI
