#include "Engine/Audio/XAudio2Manager.h"
#include "System/Core/Logger.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <vector>

namespace Engine::Audio
{
    namespace
    {
        i16 FloatToPCM16(f32 sample) noexcept
        {
            const f32 clamped = std::clamp(sample, -1.0f, 1.0f);
            return static_cast<i16>(clamped * 32767.0f);
        }
    } // namespace

    AudioManager::~AudioManager()
    {
        Shutdown();
    }

    bool AudioManager::Initialize(const std::filesystem::path& projectRoot)
    {
        m_projectRoot = projectRoot;
        if (!m_engine.Initialize())
        {
            ENGINE_LOG_WARN("Audio", "AudioEngine initialization failed; continuing without audio output.");
            return false;
        }

        const auto audioDir = m_projectRoot.empty()
            ? std::filesystem::path("Assets/Audio")
            : (m_projectRoot / "Assets" / "Audio");
        m_engine.PreloadDefaultAudioBank(audioDir);

        // Register fallback aliases before procedural synthesis
        m_engine.RegisterAlias("se_hit_impact", "se_sword_hit");
        m_engine.RegisterAlias("se_dodge", "se_dash");
        m_engine.RegisterAlias("se_enemy_hit", "se_player_hit");
        m_engine.RegisterAlias("se_slash_upper", "se_sword_swing_heavy");

        SynthesizeBuiltInSounds();
        SyncBusVolumes();
        m_engine.SetReverbEnvironment(ReverbEnvironment::RuinedCity);
        ENGINE_LOG_INFO("Audio", "AudioManager upgraded to 3D Spatial AudioEngine (X3DAudio + XAudio2FX Reverb + Crossfade + Ducking).");
        return true;
    }

    void AudioManager::Shutdown()
    {
        m_currentBGMKey.clear();
        m_cueLastPlayed.clear();
        m_engine.Shutdown();
    }

    void AudioManager::Update(f32 deltaTimeSec)
    {
        const f32 clampedDt = std::clamp(deltaTimeSec, 0.0f, 0.1f);
        m_engine.Update(clampedDt);
    }

    void AudioManager::ApplyAudioConfig(const Serialization::AudioConfig& config)
    {
        m_cues = config.Cues;
        for (const auto& [fromKey, toKey] : config.Aliases)
        {
            m_engine.RegisterAlias(fromKey, toKey);
        }
    }

    bool AudioManager::CheckCueCooldown(const std::string& cueName, f32 cooldownSec)
    {
        if (cooldownSec <= 0.0001f)
        {
            return true;
        }
        const auto now = std::chrono::steady_clock::now();
        if (const auto lastIt = m_cueLastPlayed.find(cueName); lastIt != m_cueLastPlayed.end())
        {
            const f32 elapsed = std::chrono::duration<f32>(now - lastIt->second).count();
            if (elapsed < cooldownSec)
            {
                return false;
            }
        }
        m_cueLastPlayed[cueName] = now;
        return true;
    }

    f32 AudioManager::ComputePitchJitter(f32 jitterAmount) noexcept
    {
        if (jitterAmount <= 0.0001f) return 1.0f;
        m_pitchRngState = m_pitchRngState * 1664525u + 1013904223u;
        const f32 unit = static_cast<f32>((m_pitchRngState >> 8) & 0x00FFFFFFu) / static_cast<f32>(0x01000000u);
        return 1.0f + (unit * 2.0f - 1.0f) * jitterAmount;
    }

    void AudioManager::PlaySE(const std::string& assetPathOrKey, f32 volume, f32 pitchRatio, f32 pitchJitter)
    {
        if (!m_engine.IsInitialized() || assetPathOrKey.empty()) return;
        m_engine.PlaySe2D(assetPathOrKey, volume, pitchRatio, pitchJitter);
    }

    void AudioManager::PlayCue(const std::string& cueName, f32 volumeScale, f32 pitchScale)
    {
        if (!m_engine.IsInitialized() || cueName.empty()) return;
        if (const auto it = m_cues.find(cueName); it != m_cues.end())
        {
            const auto& cue = it->second;
            if (!CheckCueCooldown(cueName, cue.CooldownSec))
            {
                return;
            }
            const f32 jitterMult = ComputePitchJitter(cue.PitchJitter);
            m_engine.PlaySe2D(cue.SoundKey, cue.Volume * volumeScale, cue.Pitch * pitchScale * jitterMult, 0.0f);
            return;
        }
        m_engine.PlaySe2D(cueName, volumeScale, pitchScale, 0.03f);
    }

    void AudioManager::PlaySE3D(
        const std::string& assetPathOrKey,
        const System::Math::Vector3& worldPos,
        f32 volume,
        f32 pitchRatio,
        f32 minDist,
        f32 maxDist,
        f32 reverbSend)
    {
        if (!m_engine.IsInitialized() || assetPathOrKey.empty()) return;
        SpatialPlayDesc desc{};
        desc.Position = worldPos;
        desc.Volume = volume;
        desc.Pitch = pitchRatio * ComputePitchJitter(0.04f);
        desc.MinDistance = minDist;
        desc.MaxDistance = maxDist;
        desc.ReverbSend = reverbSend;
        m_engine.PlaySe3D(assetPathOrKey, desc);
    }

    void AudioManager::PlayCue3D(
        const std::string& cueName,
        const System::Math::Vector3& worldPos,
        f32 volumeScale,
        f32 pitchScale,
        f32 minDist,
        f32 maxDist)
    {
        if (!m_engine.IsInitialized() || cueName.empty()) return;
        if (const auto it = m_cues.find(cueName); it != m_cues.end())
        {
            const auto& cue = it->second;
            if (!CheckCueCooldown(cueName, cue.CooldownSec))
            {
                return;
            }
            SpatialPlayDesc desc{};
            desc.Position = worldPos;
            desc.Volume = cue.Volume * volumeScale;
            desc.Pitch = cue.Pitch * pitchScale * ComputePitchJitter(std::max(0.02f, cue.PitchJitter));
            desc.MinDistance = minDist;
            desc.MaxDistance = maxDist;
            desc.ReverbSend = 0.45f;
            m_engine.PlaySe3D(cue.SoundKey, desc);
            return;
        }
        PlaySE3D(cueName, worldPos, volumeScale, pitchScale, minDist, maxDist);
    }

    void AudioManager::SetListener(
        const System::Math::Vector3& position,
        const System::Math::Vector3& forward,
        const System::Math::Vector3& up) noexcept
    {
        m_engine.SetListener(position, forward, up);
    }

    void AudioManager::SetReverbEnvironment(ReverbEnvironment env)
    {
        m_engine.SetReverbEnvironment(env);
    }

    void AudioManager::PlayBGM(const std::string& assetPathOrKey, f32 volume, f32 fadeSeconds)
    {
        if (!m_engine.IsInitialized() || assetPathOrKey.empty()) return;
        m_currentBGMKey = assetPathOrKey;
        m_engine.PlayBgm(assetPathOrKey, fadeSeconds, true, std::clamp(volume, 0.0f, 1.5f));
    }

    void AudioManager::StopBGM(f32 fadeSeconds)
    {
        m_currentBGMKey.clear();
        m_engine.StopBgm(fadeSeconds);
    }

    void AudioManager::StartAmbientLoop(const std::string& clipId, f32 volume)
    {
        m_engine.StartAmbientLoop(clipId, volume);
    }

    void AudioManager::StopAmbientLoop()
    {
        m_engine.StopAmbientLoop();
    }

    void AudioManager::SyncBusVolumes() noexcept
    {
        AudioBusVolumes vols{};
        vols.Master = m_masterVolume;
        vols.Bgm = m_bgmVolume;
        vols.Se = m_seVolume;
        vols.Ambient = m_ambientVolume * m_bgmVolume;
        m_engine.SetVolumes(vols);
    }

    void AudioManager::SetMasterVolume(f32 vol) noexcept
    {
        m_masterVolume = std::clamp(vol, 0.0f, 1.0f);
        SyncBusVolumes();
    }

    void AudioManager::SetBGMVolume(f32 vol) noexcept
    {
        m_bgmVolume = std::clamp(vol, 0.0f, 1.0f);
        SyncBusVolumes();
    }

    void AudioManager::SetSEVolume(f32 vol) noexcept
    {
        m_seVolume = std::clamp(vol, 0.0f, 1.0f);
        SyncBusVolumes();
    }

    void AudioManager::SynthesizeBuiltInSounds()
    {
        constexpr u32 kSampleRate = 44100;
        constexpr f32 kTwoPi = 2.0f * std::numbers::pi_v<f32>;
        std::mt19937 rng(0x5EED1234u);
        std::uniform_real_distribution<f32> noiseDist(-1.0f, 1.0f);

        // 1. Footstep (crisp concrete/rubble impact tap + soft grit burst)
        {
            const u32 count = static_cast<u32>(kSampleRate * 0.085f);
            std::vector<i16> samples(count);
            f32 lp = 0.0f;
            f32 phase = 0.0f;
            for (u32 i = 0; i < count; ++i)
            {
                const f32 t = static_cast<f32>(i) / static_cast<f32>(count);
                const f32 thudEnv = std::exp(-t * 28.0f);
                const f32 gritEnv = std::sin(std::min(1.0f, t * 2.2f) * std::numbers::pi_v<f32>) * std::exp(-t * 12.0f);
                lp += 0.22f * (noiseDist(rng) - lp);
                phase += (kTwoPi * (130.0f - 65.0f * t)) / static_cast<f32>(kSampleRate);
                const f32 sig = std::sin(phase) * thudEnv * 0.55f + lp * gritEnv * 0.65f;
                samples[i] = FloatToPCM16(sig * 0.72f);
            }
            m_engine.RegisterProceduralMonoPcm16("se_footstep", samples, kSampleRate);
        }

        // 2. Enemy Attack Peak Warning Flash (sharp metallic chime + rising tension ping)
        {
            const u32 count = static_cast<u32>(kSampleRate * 0.22f);
            std::vector<i16> samples(count);
            f32 p1 = 0.0f, p2 = 0.0f;
            for (u32 i = 0; i < count; ++i)
            {
                const f32 t = static_cast<f32>(i) / static_cast<f32>(count);
                const f32 attack = std::min(1.0f, t * 30.0f);
                const f32 env = attack * std::exp(-t * 8.5f);
                const f32 f1 = 1320.0f + 680.0f * t;
                const f32 f2 = 2640.0f + 920.0f * t;
                p1 += (kTwoPi * f1) / static_cast<f32>(kSampleRate);
                p2 += (kTwoPi * f2) / static_cast<f32>(kSampleRate);
                const f32 sig = (std::sin(p1) * 0.62f + std::sin(p2) * 0.38f) * env;
                samples[i] = FloatToPCM16(sig * 0.80f);
            }
            m_engine.RegisterProceduralMonoPcm16("se_enemy_warning", samples, kSampleRate);
        }

        // 3. Dodge Charge Empty Feedback (muted low double-click)
        {
            const u32 count = static_cast<u32>(kSampleRate * 0.09f);
            std::vector<i16> samples(count);
            f32 p = 0.0f;
            for (u32 i = 0; i < count; ++i)
            {
                const f32 t = static_cast<f32>(i) / static_cast<f32>(count);
                const f32 env = std::exp(-t * 32.0f);
                p += (kTwoPi * 240.0f) / static_cast<f32>(kSampleRate);
                samples[i] = FloatToPCM16(std::sin(p) * env * 0.45f);
            }
            m_engine.RegisterProceduralMonoPcm16("se_dodge_empty", samples, kSampleRate);
        }

        // 4. Weapon Style Swap Metallic Shing
        {
            const u32 count = static_cast<u32>(kSampleRate * 0.24f);
            std::vector<i16> samples(count);
            f32 p1 = 0.0f, p2 = 0.0f, lp = 0.0f;
            for (u32 i = 0; i < count; ++i)
            {
                const f32 t = static_cast<f32>(i) / static_cast<f32>(count);
                const f32 env = std::min(1.0f, t * 24.0f) * std::exp(-t * 7.0f);
                p1 += (kTwoPi * (1680.0f - 420.0f * t)) / static_cast<f32>(kSampleRate);
                p2 += (kTwoPi * (3120.0f - 620.0f * t)) / static_cast<f32>(kSampleRate);
                lp += 0.35f * (noiseDist(rng) - lp);
                const f32 sig = (std::sin(p1) * 0.48f + std::sin(p2) * 0.32f + lp * 0.35f * std::exp(-t * 14.0f)) * env;
                samples[i] = FloatToPCM16(sig * 0.78f);
            }
            m_engine.RegisterProceduralMonoPcm16("se_weapon_swap", samples, kSampleRate);
        }

        // 5. Ruined City Ambient Wind + Distant Embers Loop (3.5s seamless)
        {
            const u32 count = static_cast<u32>(kSampleRate * 3.5f);
            std::vector<i16> samples(count);
            f32 lp1 = 0.0f, lp2 = 0.0f;
            for (u32 i = 0; i < count; ++i)
            {
                const f32 u = static_cast<f32>(i) / static_cast<f32>(count);
                const f32 gust = 0.55f + 0.45f * std::sin(u * kTwoPi);
                const f32 n = noiseDist(rng);
                lp1 += 0.014f * (n - lp1);
                lp2 += 0.004f * (lp1 - lp2);
                const f32 sub = std::sin(u * kTwoPi * 12.0f) * 0.04f;
                const f32 edgeFade = std::min(1.0f, std::min(u, 1.0f - u) * 24.0f);
                samples[i] = FloatToPCM16((lp2 * 2.4f * gust + sub) * edgeFade * 0.48f);
            }
            m_engine.RegisterProceduralMonoPcm16("se_ambient_ruins", samples, kSampleRate);
        }

        // 6. Astral Void Ambient Drone Loop for Stage EX (4.0s seamless)
        {
            const u32 count = static_cast<u32>(kSampleRate * 4.0f);
            std::vector<i16> samples(count);
            f32 lp = 0.0f;
            for (u32 i = 0; i < count; ++i)
            {
                const f32 u = static_cast<f32>(i) / static_cast<f32>(count);
                const f32 harmonic =
                    std::sin(u * kTwoPi * 220.0f) * 0.14f +
                    std::sin(u * kTwoPi * 330.0f) * 0.08f +
                    std::sin(u * kTwoPi * 55.0f) * 0.28f;
                const f32 pulse = 0.65f + 0.35f * std::sin(u * kTwoPi * 2.0f);
                lp += 0.008f * (noiseDist(rng) - lp);
                const f32 edgeFade = std::min(1.0f, std::min(u, 1.0f - u) * 20.0f);
                samples[i] = FloatToPCM16((harmonic * pulse + lp * 0.8f) * edgeFade * 0.42f);
            }
            m_engine.RegisterProceduralMonoPcm16("se_ambient_astral", samples, kSampleRate);
        }

        // 7. Low-HP Subtle Heartbeat Double-Thump (0.42s)
        {
            const u32 count = static_cast<u32>(kSampleRate * 0.42f);
            std::vector<i16> samples(count);
            f32 p1 = 0.0f, p2 = 0.0f;
            for (u32 i = 0; i < count; ++i)
            {
                const f32 sec = static_cast<f32>(i) / static_cast<f32>(kSampleRate);
                f32 sig = 0.0f;
                if (sec < 0.16f)
                {
                    const f32 t = sec / 0.16f;
                    const f32 env = std::sin(std::min(1.0f, t * 4.0f) * (std::numbers::pi_v<f32> * 0.5f)) * std::exp(-t * 5.8f);
                    p1 += (kTwoPi * (66.0f - 24.0f * t)) / static_cast<f32>(kSampleRate);
                    sig += std::sin(p1) * env * 0.85f;
                }
                if (sec >= 0.18f && sec < 0.38f)
                {
                    const f32 t = (sec - 0.18f) / 0.20f;
                    const f32 env = std::sin(std::min(1.0f, t * 4.5f) * (std::numbers::pi_v<f32> * 0.5f)) * std::exp(-t * 6.5f);
                    p2 += (kTwoPi * (56.0f - 20.0f * t)) / static_cast<f32>(kSampleRate);
                    sig += std::sin(p2) * env * 0.62f;
                }
                samples[i] = FloatToPCM16(sig * 0.72f);
            }
            m_engine.RegisterProceduralMonoPcm16("se_low_hp_pulse", samples, kSampleRate);
        }
    }
} // namespace Engine::Audio
