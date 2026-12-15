#pragma once

#include "System/Core/BuildConfig.h"
#include "System/Core/Math.h"

#include <xaudio2.h>
#include <xaudio2fx.h>
#include <x3daudio.h>

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Engine::Audio
{
    enum class ReverbEnvironment : u8
    {
        None = 0,
        Outdoor,
        Arena,
        RuinedCity,
        Cathedral,
        AstralVoid
    };

    struct AudioBusVolumes
    {
        f32 Master = 0.85f;
        f32 Bgm = 0.70f;
        f32 Se = 0.90f;
        f32 Ambient = 0.65f;
    };

    struct SpatialPlayDesc
    {
        System::Math::Vector3 Position{ 0.0f, 0.0f, 0.0f };
        System::Math::Vector3 Velocity{ 0.0f, 0.0f, 0.0f };
        f32 Volume = 1.0f;
        f32 Pitch = 1.0f;
        f32 PitchJitter = 0.04f;
        f32 MinDistance = 2.0f;
        f32 MaxDistance = 36.0f;
        f32 ReverbSend = 0.45f;
        bool Loop = false;
    };

    struct WavAsset
    {
        WAVEFORMATEXTENSIBLE Format{};
        std::vector<u8> PcmData;
        bool IsValid = false;
    };

    // Full-featured XAudio2.9 + X3DAudio + XAudio2FX Reverb audio engine.
    // Supports hierarchical submix buses (Master -> BGM / SE / Ambient + ReverbSend),
    // cross-fading BGM, voice pooling, 3D spatialization, and real-time room reverb presets.
    class AudioEngine final : public System::Core::NonCopyable
    {
    public:
        AudioEngine() = default;
        ~AudioEngine();

        bool Initialize();
        void Shutdown();

        void Update(f32 deltaTimeSec);

        // Listener update (driven by camera or player transform)
        void SetListener(
            const System::Math::Vector3& position,
            const System::Math::Vector3& forward,
            const System::Math::Vector3& up,
            const System::Math::Vector3& velocity = { 0.0f, 0.0f, 0.0f }) noexcept;

        // Environment reverb preset switching (Arena / RuinedCity / Cathedral / AstralVoid / Outdoor)
        void SetReverbEnvironment(ReverbEnvironment env);
        void SetReverbEnvironmentByName(const std::string& presetName);
        [[nodiscard]] ReverbEnvironment GetReverbEnvironment() const noexcept { return m_reverbEnv; }

        // Bus volume control (synced with Project/UserData/Settings/user_settings.json)
        void SetVolumes(const AudioBusVolumes& volumes) noexcept;
        [[nodiscard]] const AudioBusVolumes& GetVolumes() const noexcept { return m_volumes; }
        void SetBgmDucking(bool ducked) noexcept { m_isBgmDucked = ducked; }
        void SetSlowMotionAudio(bool active) noexcept { m_isSlowMoAudio = active; }

        // Asset preloading / SoundBank lookup & procedural registration
        bool LoadWav(const std::string& clipId, const std::filesystem::path& filePath);
        void RegisterProceduralMonoPcm16(const std::string& clipId, const std::vector<i16>& samples, u32 sampleRate = 44100);
        void RegisterAlias(const std::string& aliasId, const std::string& targetId);
        void PreloadDefaultAudioBank(const std::filesystem::path& assetsAudioDir);

        // 2D SE, Ambient Loop & BGM playback
        void PlaySe2D(const std::string& clipId, f32 volume = 1.0f, f32 pitch = 1.0f, f32 pitchJitter = 0.03f);
        void PlayBgm(const std::string& clipId, f32 fadeSeconds = 1.2f, bool loop = true, f32 trackVolume = 1.0f);
        void StopBgm(f32 fadeSeconds = 0.6f);
        void StartAmbientLoop(const std::string& clipId, f32 volume = 0.22f);
        void StopAmbientLoop();
        [[nodiscard]] const std::string& GetActiveBgmClipId() const noexcept { return m_activeBgm.ClipId; }

        // 3D Spatialized SE playback with distance attenuation + XAudio2FX reverb send
        void PlaySe3D(const std::string& clipId, const SpatialPlayDesc& desc);

        [[nodiscard]] bool IsInitialized() const noexcept { return m_isInitialized; }
        [[nodiscard]] u32 GetActiveVoiceCount() const noexcept { return static_cast<u32>(m_activeSeVoices.size()); }

    private:
        struct ActiveSeVoice
        {
            IXAudio2SourceVoice* Voice = nullptr;
            std::shared_ptr<WavAsset> AssetRef;
            bool IsSpatial = false;
            SpatialPlayDesc SpatialDesc{};
            u32 SourceChannels = 1;
        };

        struct BgmChannel
        {
            IXAudio2SourceVoice* Voice = nullptr;
            std::shared_ptr<WavAsset> AssetRef;
            std::string ClipId;
            f32 CurrentGain = 0.0f;
            f32 TargetGain = 0.0f;
            f32 TrackVolume = 1.0f;
            f32 FadeSpeed = 1.0f;
        };

        [[nodiscard]] std::shared_ptr<WavAsset> ResolveClip(const std::string& clipIdOrPath);
        bool DecodeWavFile(const std::filesystem::path& filePath, WavAsset& outAsset) const;
        void ApplySpatialMatrix(ActiveSeVoice& active);
        void UpdateBgmCrossfade(f32 deltaTimeSec);
        void ReclaimFinishedVoices();
        void DestroyBgmChannel(BgmChannel& ch);

        IXAudio2* m_xaudio2 = nullptr;
        IXAudio2MasteringVoice* m_masterVoice = nullptr;
        IXAudio2SubmixVoice* m_bgmBus = nullptr;
        IXAudio2SubmixVoice* m_seBus = nullptr;
        IXAudio2SubmixVoice* m_ambientBus = nullptr;
        IXAudio2SubmixVoice* m_reverbBus = nullptr;
        IUnknown* m_reverbEffect = nullptr;

        X3DAUDIO_HANDLE m_x3dHandle{};
        X3DAUDIO_LISTENER m_listener{};
        u32 m_masterChannels = 2;
        DWORD m_channelMask = SPEAKER_STEREO;

        AudioBusVolumes m_volumes{};
        ReverbEnvironment m_reverbEnv = ReverbEnvironment::Arena;
        bool m_isBgmDucked = false;
        bool m_isSlowMoAudio = false;
        f32 m_currentDuckGain = 1.0f;
        f32 m_currentBgmPitch = 1.0f;

        BgmChannel m_activeBgm{};
        BgmChannel m_fadingBgm{};
        IXAudio2SourceVoice* m_ambientVoice = nullptr;
        std::shared_ptr<WavAsset> m_ambientAssetRef;
        std::string m_ambientClipId;
        std::vector<ActiveSeVoice> m_activeSeVoices;
        std::unordered_map<std::string, std::shared_ptr<WavAsset>> m_soundBank;
        std::unordered_map<std::string, std::string> m_aliases;

        u32 m_rngState = 0x5A17C391u;
        bool m_isInitialized = false;
        bool m_comInitialized = false;
    };
} // namespace Engine::Audio
