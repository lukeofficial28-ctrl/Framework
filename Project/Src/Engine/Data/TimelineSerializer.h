#pragma once

#include "Engine/Animation/Skeleton.h"

#include <filesystem>

namespace Engine::Serialization
{
    class TimelineSerializer final
    {
    public:
        static bool SaveTimeline(
            const std::filesystem::path& path,
            const Animation::AnimationClipTimeline& timeline);

        static bool LoadTimeline(
            const std::filesystem::path& path,
            Animation::AnimationClipTimeline& outTimeline);
    };
} // namespace Engine::Serialization
