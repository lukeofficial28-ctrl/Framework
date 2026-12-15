#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/CoreTypes.h"
#include "System/Core/Math.h"
#include "Engine/Audio/AudioEngine.h"
#include "Engine/Data/GameConfigManager.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <unordered_map>

namespace Engine::Audio
{
    // High-level game AudioManager backed by Engine::Audio::AudioEngine
    // (XAudio2.9 + X3DAudio 3D spatialization + XAudio2FX Reverb + BGM crossfade + ducking).
    class AudioManager final : public System::Core::NonCopyable
    {
    public:
        AudioManager() = default;
        ~AudioManager();

        bool Initialize(const std::filesystem::path& projectRoot = {});
        void Shutdown();
        void Update(f32 deltaTimeSec = 1.0f / 60.0f);

        // 2D SE & JSON-driven Audio Cue playback
        void PlaySE(const std::string& assetPathOrKey, f32 volume = 1.0f, f32 pitchRatio = 1.0f, f32 pitchJitter = 0.0f);
        void ApplyAudioConfig(const Serialization::AudioConfig& config);
        void PlayCue(const std::string& cueName, f32 volumeScale = 1.0f, f32 pitchScale = 1.0f);

        // 3D Spatialized SE & Cue playback (X3DAudio panning + distance falloff + room reverb send)
        void PlaySE3D(
            const std::string& assetPathOrKey,
            const System::Math::Vector3& worldPos,
            f32 volume = 1.0f,
            f32 pitchRatio = 1.0f,
            f32 minDist = 2.5f,
            f32 maxDist = 34.0f,
            f32 reverbSend = 0.42f);
        void PlayCue3D(
            const std::string& cueName,
            const System::Math::Vector3& worldPos,
            f32 volumeScale = 1.0f,
            f32 pitchScale = 1.0f,
            f32 minDist = 2.5f,
            f32 maxDist = 34.0f);

        // Listener, Room Reverb & Dynamic Mixing controls
        void SetListener(
            const System::Math::Vector3& position,
            const System::Math::Vector3& forward,
            const System::Math::Vector3& up) noexcept;
        void SetReverbEnvironment(ReverbEnvironment env);
        void SetBgmDucking(bool ducked) noexcept { m_engine.SetBgmDucking(ducked); }
        void SetSlowMotionAudio(bool active) noexcept { m_engine.SetSlowMotionAudio(active); }

        // Smooth cross-fading BGM & looping environment ambience
        void PlayBGM(const std::string& assetPathOrKey, f32 volume = 0.38f, f32 fadeSeconds = 1.0f);
        void StopBGM(f32 fadeSeconds = 0.55f);
        void StartAmbientLoop(const std::string& clipId, f32 volume = 0.20f);
        void StopAmbientLoop();
        [[nodiscard]] const std::string& GetCurrentBGMKey() const noexcept { return m_currentBGMKey; }

        void SetMasterVolume(f32 vol) noexcept;
        void SetBGMVolume(f32 vol) noexcept;
        void SetSEVolume(f32 vol) noexcept;
        [[nodiscard]] f32 GetMasterVolume() const noexcept { return m_masterVolume; }
        [[nodiscard]] f32 GetBGMVolume() const noexcept { return m_bgmVolume; }
        [[nodiscard]] f32 GetSEVolume() const noexcept { return m_seVolume; }

        [[nodiscard]] bool IsInitialized() const noexcept { return m_engine.IsInitialized(); }
        [[nodiscard]] AudioEngine& GetEngine() noexcept { return m_engine; }

    private:
        void SynthesizeBuiltInSounds();
        void SyncBusVolumes() noexcept;
        bool CheckCueCooldown(const std::string& cueName, f32 cooldownSec);
        f32 ComputePitchJitter(f32 jitterAmount) noexcept;

        AudioEngine m_engine;
        std::filesystem::path m_projectRoot;
        std::unordered_map<std::string, Serialization::AudioCueDef> m_cues;
        std::unordered_map<std::string, std::chrono::steady_clock::time_point> m_cueLastPlayed;
        u32 m_pitchRngState = 0x9E3779B9u;

        std::string m_currentBGMKey;
        f32 m_masterVolume = 1.0f;
        f32 m_bgmVolume = 0.85f;
        f32 m_seVolume = 1.0f;
        f32 m_ambientVolume = 0.65f;
    };

    using XAudio2Manager = AudioManager;
} // namespace Engine::Audio
