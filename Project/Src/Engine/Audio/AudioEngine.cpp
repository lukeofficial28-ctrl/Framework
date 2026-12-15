#include "Engine/Audio/AudioEngine.h"

#include "System/Core/Logger.h"
#include "System/Platform/FileSystem.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <numbers>

namespace Engine::Audio
{
    namespace
    {
        constexpr u32 kMaxSimultaneousSeVoices = 48u;

        f32 SafeFinite(f32 v, f32 fallback) noexcept
        {
            return std::isfinite(v) ? v : fallback;
        }
    } // namespace

    AudioEngine::~AudioEngine()
    {
        Shutdown();
    }

    bool AudioEngine::Initialize()
    {
        if (m_isInitialized)
        {
            return true;
        }

        const HRESULT comHr = ::CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(comHr))
        {
            m_comInitialized = true;
        }

        if (FAILED(::XAudio2Create(&m_xaudio2, 0, XAUDIO2_DEFAULT_PROCESSOR)))
        {
            ENGINE_LOG_WARN("Audio", "XAudio2Create failed; running with silent audio fallback.");
            return false;
        }

        if (FAILED(m_xaudio2->CreateMasteringVoice(&m_masterVoice)))
        {
            ENGINE_LOG_WARN("Audio", "CreateMasteringVoice failed (no audio output device?).");
            Shutdown();
            return false;
        }

        XAUDIO2_VOICE_DETAILS masterDetails{};
        m_masterVoice->GetVoiceDetails(&masterDetails);
        m_masterChannels = std::max<u32>(1u, masterDetails.InputChannels);
        m_masterVoice->GetChannelMask(&m_channelMask);
        if (m_channelMask == 0)
        {
            m_channelMask = SPEAKER_STEREO;
        }

        // Create clean hierarchical submix buses: BGM, SE, Ambient -> MasteringVoice
        // (Avoids unstable XAudio2FX Reverb APO IIR NaN lockups across heterogeneous Windows audio drivers)
        const u32 sampleRate = masterDetails.InputSampleRate > 0 ? masterDetails.InputSampleRate : 48000u;
        if (FAILED(m_xaudio2->CreateSubmixVoice(&m_bgmBus, m_masterChannels, sampleRate, 0, 1)) ||
            FAILED(m_xaudio2->CreateSubmixVoice(&m_seBus, m_masterChannels, sampleRate, 0, 1)) ||
            FAILED(m_xaudio2->CreateSubmixVoice(&m_ambientBus, m_masterChannels, sampleRate, 0, 1)))
        {
            ENGINE_LOG_WARN("Audio", "Failed to create XAudio2 submix buses.");
            Shutdown();
            return false;
        }

        m_reverbBus = nullptr;
        m_reverbEffect = nullptr;

        m_listener.Position    = { 0.0f, 1.5f, 0.0f };
        m_listener.OrientFront = { 0.0f, 0.0f, 1.0f };
        m_listener.OrientTop   = { 0.0f, 1.0f, 0.0f };
        m_listener.Velocity    = { 0.0f, 0.0f, 0.0f };

        m_isInitialized = true;
        SetVolumes(m_volumes);
        SetReverbEnvironment(ReverbEnvironment::Arena);

        ENGINE_LOG_INFO("Audio", "3D Spatial AudioEngine (XAudio2.9 Submix Buses + Constant-Power 3D Panning + Crossfade + Ducking) initialized.");
        return true;
    }

    void AudioEngine::Shutdown()
    {
        StopAmbientLoop();
        DestroyBgmChannel(m_activeBgm);
        DestroyBgmChannel(m_fadingBgm);

        for (auto& se : m_activeSeVoices)
        {
            if (se.Voice)
            {
                se.Voice->Stop(0);
                se.Voice->FlushSourceBuffers();
                se.Voice->DestroyVoice();
            }
        }
        m_activeSeVoices.clear();

        if (m_reverbBus)  { m_reverbBus->DestroyVoice();  m_reverbBus = nullptr; }
        if (m_ambientBus) { m_ambientBus->DestroyVoice(); m_ambientBus = nullptr; }
        if (m_seBus)      { m_seBus->DestroyVoice();      m_seBus = nullptr; }
        if (m_bgmBus)     { m_bgmBus->DestroyVoice();     m_bgmBus = nullptr; }
        if (m_masterVoice){ m_masterVoice->DestroyVoice();m_masterVoice = nullptr; }

        if (m_reverbEffect)
        {
            m_reverbEffect->Release();
            m_reverbEffect = nullptr;
        }
        if (m_xaudio2)
        {
            m_xaudio2->Release();
            m_xaudio2 = nullptr;
        }
        if (m_comInitialized)
        {
            ::CoUninitialize();
            m_comInitialized = false;
        }

        m_soundBank.clear();
        m_aliases.clear();
        m_isInitialized = false;
    }

    void AudioEngine::SetListener(
        const System::Math::Vector3& position,
        const System::Math::Vector3& forward,
        const System::Math::Vector3& up,
        const System::Math::Vector3& velocity) noexcept
    {
        const f32 px = SafeFinite(position.X, 0.0f);
        const f32 py = SafeFinite(position.Y, 1.5f);
        const f32 pz = SafeFinite(position.Z, 0.0f);

        f32 fx = SafeFinite(forward.X, 0.0f);
        f32 fy = SafeFinite(forward.Y, 0.0f);
        f32 fz = SafeFinite(forward.Z, 1.0f);
        const f32 fLen = std::sqrt(fx * fx + fy * fy + fz * fz);
        if (fLen > 1e-4f) { fx /= fLen; fy /= fLen; fz /= fLen; }
        else { fx = 0.0f; fy = 0.0f; fz = 1.0f; }

        f32 ux = SafeFinite(up.X, 0.0f);
        f32 uy = SafeFinite(up.Y, 1.0f);
        f32 uz = SafeFinite(up.Z, 0.0f);
        const f32 uLen = std::sqrt(ux * ux + uy * uy + uz * uz);
        if (uLen > 1e-4f) { ux /= uLen; uy /= uLen; uz /= uLen; }
        else { ux = 0.0f; uy = 1.0f; uz = 0.0f; }

        m_listener.Position    = { px, py, pz };
        m_listener.OrientFront = { fx, fy, fz };
        m_listener.OrientTop   = { ux, uy, uz };
        m_listener.Velocity    = { SafeFinite(velocity.X, 0.0f), SafeFinite(velocity.Y, 0.0f), SafeFinite(velocity.Z, 0.0f) };
    }

    void AudioEngine::SetReverbEnvironment(ReverbEnvironment env)
    {
        m_reverbEnv = env;
    }

    void AudioEngine::SetReverbEnvironmentByName(const std::string& presetName)
    {
        if (presetName == "None")       SetReverbEnvironment(ReverbEnvironment::None);
        else if (presetName == "Outdoor")    SetReverbEnvironment(ReverbEnvironment::Outdoor);
        else if (presetName == "RuinedCity") SetReverbEnvironment(ReverbEnvironment::RuinedCity);
        else if (presetName == "Cathedral")  SetReverbEnvironment(ReverbEnvironment::Cathedral);
        else if (presetName == "AstralVoid") SetReverbEnvironment(ReverbEnvironment::AstralVoid);
        else                                 SetReverbEnvironment(ReverbEnvironment::Arena);
    }

    void AudioEngine::SetVolumes(const AudioBusVolumes& volumes) noexcept
    {
        m_volumes.Master  = std::clamp(SafeFinite(volumes.Master, 0.85f), 0.0f, 2.0f);
        m_volumes.Bgm     = std::clamp(SafeFinite(volumes.Bgm, 0.70f), 0.0f, 2.0f);
        m_volumes.Se      = std::clamp(SafeFinite(volumes.Se, 0.90f), 0.0f, 2.0f);
        m_volumes.Ambient = std::clamp(SafeFinite(volumes.Ambient, 0.65f), 0.0f, 2.0f);
        if (!m_isInitialized)
        {
            return;
        }
        const f32 safeDuck = std::clamp(SafeFinite(m_currentDuckGain, 1.0f), 0.05f, 1.0f);
        if (m_masterVoice) m_masterVoice->SetVolume(m_volumes.Master);
        if (m_bgmBus)      m_bgmBus->SetVolume(std::clamp(m_volumes.Bgm * safeDuck, 0.0f, 2.0f));
        if (m_seBus)       m_seBus->SetVolume(m_volumes.Se);
        if (m_ambientBus)  m_ambientBus->SetVolume(m_volumes.Ambient);
    }

    bool AudioEngine::DecodeWavFile(const std::filesystem::path& filePath, WavAsset& outAsset) const
    {
        std::ifstream file(filePath, std::ios::binary);
        if (!file.is_open())
        {
            return false;
        }

        char riffHeader[12]{};
        file.read(riffHeader, 12);
        if (std::memcmp(riffHeader, "RIFF", 4) != 0 || std::memcmp(riffHeader + 8, "WAVE", 4) != 0)
        {
            return false;
        }

        bool hasFmt = false;
        bool hasData = false;
        while (file && (!hasFmt || !hasData))
        {
            char chunkId[4]{};
            u32 chunkSize = 0;
            file.read(chunkId, 4);
            file.read(reinterpret_cast<char*>(&chunkSize), sizeof(u32));
            if (!file) break;

            if (std::memcmp(chunkId, "fmt ", 4) == 0)
            {
                const u32 readSize = std::min<u32>(chunkSize, sizeof(WAVEFORMATEXTENSIBLE));
                std::memset(&outAsset.Format, 0, sizeof(WAVEFORMATEXTENSIBLE));
                file.read(reinterpret_cast<char*>(&outAsset.Format), readSize);
                if (chunkSize > readSize)
                {
                    file.seekg(chunkSize - readSize, std::ios::cur);
                }
                hasFmt = true;
            }
            else if (std::memcmp(chunkId, "data", 4) == 0)
            {
                outAsset.PcmData.resize(chunkSize);
                file.read(reinterpret_cast<char*>(outAsset.PcmData.data()), chunkSize);
                hasData = true;
            }
            else
            {
                file.seekg(chunkSize + (chunkSize & 1u), std::ios::cur);
            }
        }

        outAsset.IsValid = hasFmt && hasData && !outAsset.PcmData.empty() && outAsset.Format.Format.nChannels > 0;
        return outAsset.IsValid;
    }

    bool AudioEngine::LoadWav(const std::string& clipId, const std::filesystem::path& filePath)
    {
        auto asset = std::make_shared<WavAsset>();
        if (!DecodeWavFile(filePath, *asset))
        {
            return false;
        }
        std::string key = clipId;
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        m_soundBank[key] = std::move(asset);
        return true;
    }

    void AudioEngine::RegisterProceduralMonoPcm16(const std::string& clipId, const std::vector<i16>& samples, u32 sampleRate)
    {
        if (samples.empty() || clipId.empty()) return;
        std::string key = clipId;
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (m_soundBank.find(key) != m_soundBank.end()) return;

        auto asset = std::make_shared<WavAsset>();
        asset->Format.Format.wFormatTag = WAVE_FORMAT_PCM;
        asset->Format.Format.nChannels = 1;
        asset->Format.Format.nSamplesPerSec = sampleRate;
        asset->Format.Format.wBitsPerSample = 16;
        asset->Format.Format.nBlockAlign = 2;
        asset->Format.Format.nAvgBytesPerSec = sampleRate * 2;
        asset->Format.Format.cbSize = 0;
        asset->PcmData.resize(samples.size() * sizeof(i16));
        std::memcpy(asset->PcmData.data(), samples.data(), asset->PcmData.size());
        asset->IsValid = true;
        m_soundBank[key] = std::move(asset);
    }

    void AudioEngine::RegisterAlias(const std::string& aliasId, const std::string& targetId)
    {
        std::string from = aliasId;
        std::string to = targetId;
        std::transform(from.begin(), from.end(), from.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        std::transform(to.begin(), to.end(), to.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        m_aliases[from] = to;
    }

    void AudioEngine::PreloadDefaultAudioBank(const std::filesystem::path& assetsAudioDir)
    {
        std::error_code ec;
        if (!std::filesystem::exists(assetsAudioDir, ec))
        {
            return;
        }

        u32 loadedCount = 0;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(assetsAudioDir, ec))
        {
            if (!entry.is_regular_file(ec)) continue;
            if (entry.path().extension() != ".wav" && entry.path().extension() != ".WAV") continue;

            const std::string stem = entry.path().stem().string();
            if (LoadWav(stem, entry.path()))
            {
                ++loadedCount;
            }
        }
        ENGINE_LOG_INFO("Audio", "Preloaded " + std::to_string(loadedCount) + " WAV assets into SoundBank.");
    }

    std::shared_ptr<WavAsset> AudioEngine::ResolveClip(const std::string& clipIdOrPath)
    {
        std::string lowerKey = clipIdOrPath;
        std::transform(lowerKey.begin(), lowerKey.end(), lowerKey.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

        if (auto alIt = m_aliases.find(lowerKey); alIt != m_aliases.end())
        {
            lowerKey = alIt->second;
        }

        if (auto it = m_soundBank.find(lowerKey); it != m_soundBank.end())
        {
            return it->second;
        }

        const std::filesystem::path p(clipIdOrPath);
        std::string stem = p.stem().string();
        std::transform(stem.begin(), stem.end(), stem.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (auto alIt = m_aliases.find(stem); alIt != m_aliases.end())
        {
            stem = alIt->second;
        }
        if (auto it = m_soundBank.find(stem); it != m_soundBank.end())
        {
            return it->second;
        }

        const auto fullPath = System::Platform::FileSystem::Get().ResolveAssetPath(p);
        if (std::filesystem::exists(fullPath) && LoadWav(stem, fullPath))
        {
            return m_soundBank[stem];
        }
        return nullptr;
    }

    void AudioEngine::PlaySe2D(const std::string& clipId, f32 volume, f32 pitch, f32 pitchJitter)
    {
        if (!m_isInitialized || !m_seBus)
        {
            return;
        }
        auto asset = ResolveClip(clipId);
        if (!asset || !asset->IsValid)
        {
            return;
        }

        ReclaimFinishedVoices();
        if (m_activeSeVoices.size() >= kMaxSimultaneousSeVoices)
        {
            if (m_activeSeVoices.front().Voice)
            {
                m_activeSeVoices.front().Voice->Stop(0);
                m_activeSeVoices.front().Voice->FlushSourceBuffers();
                m_activeSeVoices.front().Voice->DestroyVoice();
            }
            m_activeSeVoices.erase(m_activeSeVoices.begin());
        }

        XAUDIO2_SEND_DESCRIPTOR sends[1] = { { 0, m_seBus } };
        XAUDIO2_VOICE_SENDS voiceSends{ 1, sends };

        IXAudio2SourceVoice* voice = nullptr;
        if (FAILED(m_xaudio2->CreateSourceVoice(&voice, &asset->Format.Format, 0, XAUDIO2_DEFAULT_FREQ_RATIO, nullptr, &voiceSends)))
        {
            return;
        }

        m_rngState ^= m_rngState << 13;
        m_rngState ^= m_rngState >> 17;
        m_rngState ^= m_rngState << 5;
        const f32 randNorm = (static_cast<f32>(m_rngState & 0xFFFFu) / 32768.0f) - 1.0f;
        const f32 finalPitch = std::clamp(SafeFinite(pitch + randNorm * pitchJitter, 1.0f), 0.5f, 2.0f);

        voice->SetVolume(std::clamp(SafeFinite(volume, 1.0f), 0.0f, 2.0f));
        voice->SetFrequencyRatio(finalPitch);

        XAUDIO2_BUFFER buf{};
        buf.AudioBytes = static_cast<UINT32>(asset->PcmData.size());
        buf.pAudioData = asset->PcmData.data();
        buf.Flags = XAUDIO2_END_OF_STREAM;
        if (FAILED(voice->SubmitSourceBuffer(&buf)) || FAILED(voice->Start(0)))
        {
            voice->DestroyVoice();
            return;
        }

        ActiveSeVoice active{};
        active.Voice = voice;
        active.AssetRef = std::move(asset);
        active.IsSpatial = false;
        active.SourceChannels = std::max<u32>(1u, active.AssetRef->Format.Format.nChannels);
        m_activeSeVoices.push_back(std::move(active));
    }

    void AudioEngine::PlaySe3D(const std::string& clipId, const SpatialPlayDesc& desc)
    {
        if (!m_isInitialized || !m_seBus)
        {
            return;
        }
        auto asset = ResolveClip(clipId);
        if (!asset || !asset->IsValid)
        {
            return;
        }

        ReclaimFinishedVoices();
        if (m_activeSeVoices.size() >= kMaxSimultaneousSeVoices)
        {
            if (m_activeSeVoices.front().Voice)
            {
                m_activeSeVoices.front().Voice->Stop(0);
                m_activeSeVoices.front().Voice->FlushSourceBuffers();
                m_activeSeVoices.front().Voice->DestroyVoice();
            }
            m_activeSeVoices.erase(m_activeSeVoices.begin());
        }

        XAUDIO2_SEND_DESCRIPTOR sends[1] = { { 0, m_seBus } };
        XAUDIO2_VOICE_SENDS voiceSends{ 1, sends };

        IXAudio2SourceVoice* voice = nullptr;
        if (FAILED(m_xaudio2->CreateSourceVoice(&voice, &asset->Format.Format, 0, XAUDIO2_DEFAULT_FREQ_RATIO, nullptr, &voiceSends)))
        {
            return;
        }

        voice->SetVolume(std::clamp(SafeFinite(desc.Volume, 1.0f), 0.0f, 2.0f));
        voice->SetFrequencyRatio(std::clamp(SafeFinite(desc.Pitch, 1.0f), 0.5f, 2.0f));

        XAUDIO2_BUFFER buf{};
        buf.AudioBytes = static_cast<UINT32>(asset->PcmData.size());
        buf.pAudioData = asset->PcmData.data();
        buf.Flags = XAUDIO2_END_OF_STREAM;
        buf.LoopCount = desc.Loop ? XAUDIO2_LOOP_INFINITE : 0;
        if (FAILED(voice->SubmitSourceBuffer(&buf)))
        {
            voice->DestroyVoice();
            return;
        }

        ActiveSeVoice active{};
        active.Voice = voice;
        active.AssetRef = std::move(asset);
        active.IsSpatial = true;
        active.SpatialDesc = desc;
        active.SourceChannels = std::max<u32>(1u, active.AssetRef->Format.Format.nChannels);
        ApplySpatialMatrix(active);

        if (FAILED(voice->Start(0)))
        {
            voice->DestroyVoice();
            return;
        }
        m_activeSeVoices.push_back(std::move(active));
    }

    void AudioEngine::ApplySpatialMatrix(ActiveSeVoice& active)
    {
        if (!active.Voice || !m_seBus)
        {
            return;
        }

        // Strict NaN-free Constant-Power 3D Stereo Panning + Distance Attenuation
        const f32 dx = SafeFinite(active.SpatialDesc.Position.X - m_listener.Position.x, 0.0f);
        const f32 dy = SafeFinite(active.SpatialDesc.Position.Y - m_listener.Position.y, 0.0f);
        const f32 dz = SafeFinite(active.SpatialDesc.Position.Z - m_listener.Position.z, 0.0f);
        const f32 dist = std::sqrt(dx * dx + dy * dy + dz * dz);

        const f32 minDist = std::max(0.5f, SafeFinite(active.SpatialDesc.MinDistance, 2.5f));
        const f32 maxDist = std::max(minDist + 0.5f, SafeFinite(active.SpatialDesc.MaxDistance, 34.0f));
        const f32 tDist = std::clamp((dist - minDist) / (maxDist - minDist), 0.0f, 1.0f);
        const f32 rolloff = (1.0f - tDist) * (1.0f - tDist);

        // Compute listener Right vector in LH coordinates: Right = Up x Forward
        const f32 fx = m_listener.OrientFront.x;
        const f32 fy = m_listener.OrientFront.y;
        const f32 fz = m_listener.OrientFront.z;
        f32 rx = m_listener.OrientTop.y * fz - m_listener.OrientTop.z * fy;
        f32 ry = m_listener.OrientTop.z * fx - m_listener.OrientTop.x * fz;
        f32 rz = m_listener.OrientTop.x * fy - m_listener.OrientTop.y * fx;
        const f32 rLen = std::sqrt(rx * rx + ry * ry + rz * rz);
        if (rLen > 1e-4f) { rx /= rLen; ry /= rLen; rz /= rLen; }
        else { rx = 1.0f; ry = 0.0f; rz = 0.0f; }

        f32 pan = 0.0f;
        if (dist > 0.15f)
        {
            pan = std::clamp((dx * rx + dy * ry + dz * rz) / dist, -1.0f, 1.0f);
        }

        const f32 panAngle = (pan + 1.0f) * (std::numbers::pi_v<f32> * 0.25f);
        const f32 gainL = std::clamp(SafeFinite(std::cos(panAngle) * rolloff, 0.0f), 0.0f, 1.0f);
        const f32 gainR = std::clamp(SafeFinite(std::sin(panAngle) * rolloff, 0.0f), 0.0f, 1.0f);

        const u32 srcCh = std::clamp(active.SourceChannels, 1u, 8u);
        const u32 dstCh = std::clamp(m_masterChannels, 1u, 8u);
        f32 matrix[64]{};
        const f32 invSrc = 1.0f / static_cast<f32>(srcCh);

        if (dstCh == 1u)
        {
            const f32 mono = std::clamp(rolloff * invSrc, 0.0f, 1.0f);
            for (u32 s = 0; s < srcCh; ++s) matrix[s] = mono;
        }
        else
        {
            // Map onto Front-Left (0) and Front-Right (1) of destination submix bus
            for (u32 s = 0; s < srcCh; ++s)
            {
                matrix[0u * srcCh + s] = gainL * invSrc;
                matrix[1u * srcCh + s] = gainR * invSrc;
            }
        }

        active.Voice->SetOutputMatrix(m_seBus, srcCh, dstCh, matrix);
    }

    void AudioEngine::StartAmbientLoop(const std::string& clipId, f32 volume)
    {
        if (!m_isInitialized || !m_ambientBus || clipId.empty()) return;
        if (m_ambientVoice && m_ambientClipId == clipId)
        {
            m_ambientVoice->SetVolume(std::clamp(SafeFinite(volume, 0.2f), 0.0f, 1.5f));
            return;
        }
        StopAmbientLoop();

        auto asset = ResolveClip(clipId);
        if (!asset || !asset->IsValid) return;

        XAUDIO2_SEND_DESCRIPTOR sends[1] = { { 0, m_ambientBus } };
        XAUDIO2_VOICE_SENDS voiceSends{ 1, sends };
        IXAudio2SourceVoice* voice = nullptr;
        if (FAILED(m_xaudio2->CreateSourceVoice(&voice, &asset->Format.Format, 0, XAUDIO2_DEFAULT_FREQ_RATIO, nullptr, &voiceSends)))
        {
            return;
        }
        voice->SetVolume(std::clamp(SafeFinite(volume, 0.2f), 0.0f, 1.5f));

        XAUDIO2_BUFFER buf{};
        buf.AudioBytes = static_cast<UINT32>(asset->PcmData.size());
        buf.pAudioData = asset->PcmData.data();
        buf.Flags = XAUDIO2_END_OF_STREAM;
        buf.LoopCount = XAUDIO2_LOOP_INFINITE;
        if (FAILED(voice->SubmitSourceBuffer(&buf)) || FAILED(voice->Start(0)))
        {
            voice->DestroyVoice();
            return;
        }
        m_ambientVoice = voice;
        m_ambientAssetRef = std::move(asset);
        m_ambientClipId = clipId;
    }

    void AudioEngine::StopAmbientLoop()
    {
        if (m_ambientVoice)
        {
            m_ambientVoice->Stop(0);
            m_ambientVoice->FlushSourceBuffers();
            m_ambientVoice->DestroyVoice();
            m_ambientVoice = nullptr;
        }
        m_ambientAssetRef.reset();
        m_ambientClipId.clear();
    }

    void AudioEngine::PlayBgm(const std::string& clipId, f32 fadeSeconds, bool loop, f32 trackVolume)
    {
        if (!m_isInitialized || !m_bgmBus || clipId.empty())
        {
            return;
        }
        const f32 safeTrackVol = std::clamp(SafeFinite(trackVolume, 0.38f), 0.0f, 1.5f);
        if (m_activeBgm.Voice && m_activeBgm.ClipId == clipId)
        {
            m_activeBgm.TargetGain = 1.0f;
            m_activeBgm.TrackVolume = safeTrackVol;
            m_activeBgm.FadeSpeed = (fadeSeconds > 0.05f) ? (1.0f / fadeSeconds) : 20.0f;
            return;
        }

        auto asset = ResolveClip(clipId);
        if (!asset || !asset->IsValid)
        {
            ENGINE_LOG_WARN("Audio", "PlayBgm could not resolve clip: " + clipId);
            return;
        }

        DestroyBgmChannel(m_fadingBgm);
        m_fadingBgm = std::move(m_activeBgm);
        m_activeBgm = {};
        if (m_fadingBgm.Voice)
        {
            m_fadingBgm.TargetGain = 0.0f;
            m_fadingBgm.FadeSpeed = (fadeSeconds > 0.05f) ? (1.0f / fadeSeconds) : 20.0f;
        }

        XAUDIO2_SEND_DESCRIPTOR sends[1] = { { 0, m_bgmBus } };
        XAUDIO2_VOICE_SENDS voiceSends{ 1, sends };

        IXAudio2SourceVoice* voice = nullptr;
        if (FAILED(m_xaudio2->CreateSourceVoice(&voice, &asset->Format.Format, 0, XAUDIO2_DEFAULT_FREQ_RATIO, nullptr, &voiceSends)))
        {
            ENGINE_LOG_WARN("Audio", "CreateSourceVoice failed for BGM: " + clipId);
            return;
        }

        XAUDIO2_BUFFER buf{};
        buf.AudioBytes = static_cast<UINT32>(asset->PcmData.size());
        buf.pAudioData = asset->PcmData.data();
        buf.Flags = XAUDIO2_END_OF_STREAM;
        buf.LoopCount = loop ? XAUDIO2_LOOP_INFINITE : 0;
        if (FAILED(voice->SubmitSourceBuffer(&buf)) || FAILED(voice->Start(0)))
        {
            voice->DestroyVoice();
            return;
        }

        m_activeBgm.Voice = voice;
        m_activeBgm.AssetRef = std::move(asset);
        m_activeBgm.ClipId = clipId;
        m_activeBgm.TrackVolume = safeTrackVol;
        m_activeBgm.CurrentGain = (fadeSeconds > 0.05f) ? 0.0f : 1.0f;
        m_activeBgm.TargetGain = 1.0f;
        m_activeBgm.FadeSpeed = (fadeSeconds > 0.05f) ? (1.0f / fadeSeconds) : 20.0f;
        voice->SetVolume(m_activeBgm.CurrentGain * m_activeBgm.TrackVolume);
    }

    void AudioEngine::StopBgm(f32 fadeSeconds)
    {
        if (!m_activeBgm.Voice) return;
        m_activeBgm.TargetGain = 0.0f;
        m_activeBgm.FadeSpeed = (fadeSeconds > 0.05f) ? (1.0f / fadeSeconds) : 20.0f;
    }

    void AudioEngine::DestroyBgmChannel(BgmChannel& ch)
    {
        if (ch.Voice)
        {
            ch.Voice->Stop(0);
            ch.Voice->FlushSourceBuffers();
            ch.Voice->DestroyVoice();
            ch.Voice = nullptr;
        }
        ch.AssetRef.reset();
        ch.ClipId.clear();
        ch.CurrentGain = 0.0f;
        ch.TargetGain = 0.0f;
    }

    void AudioEngine::UpdateBgmCrossfade(f32 deltaTimeSec)
    {
        const f32 safeDt = std::clamp(SafeFinite(deltaTimeSec, 1.0f / 60.0f), 0.0f, 0.1f);
        const f32 targetDuck = m_isBgmDucked ? 0.35f : 1.0f;
        m_currentDuckGain = std::clamp(
            SafeFinite(System::Math::Lerp(m_currentDuckGain, targetDuck, std::clamp(safeDt * 8.0f, 0.0f, 1.0f)), 1.0f),
            0.1f, 1.0f);
        if (m_bgmBus)
        {
            m_bgmBus->SetVolume(std::clamp(m_volumes.Bgm * m_currentDuckGain, 0.0f, 2.0f));
        }
        const f32 targetPitch = m_isSlowMoAudio ? 0.86f : 1.0f;
        m_currentBgmPitch = std::clamp(
            SafeFinite(System::Math::Lerp(m_currentBgmPitch, targetPitch, std::clamp(safeDt * 12.0f, 0.0f, 1.0f)), 1.0f),
            0.5f, 2.0f);

        auto stepChannel = [&](BgmChannel& ch, bool destroyAtZero)
        {
            if (!ch.Voice) return;
            if (ch.CurrentGain < ch.TargetGain)
            {
                ch.CurrentGain = std::min(ch.TargetGain, ch.CurrentGain + ch.FadeSpeed * safeDt);
            }
            else if (ch.CurrentGain > ch.TargetGain)
            {
                ch.CurrentGain = std::max(ch.TargetGain, ch.CurrentGain - ch.FadeSpeed * safeDt);
            }
            ch.Voice->SetVolume(std::clamp(SafeFinite(ch.CurrentGain * ch.TrackVolume, 0.0f), 0.0f, 1.5f));
            ch.Voice->SetFrequencyRatio(m_currentBgmPitch);
            if (destroyAtZero && ch.TargetGain <= 0.0f && ch.CurrentGain <= 0.001f)
            {
                DestroyBgmChannel(ch);
            }
        };

        stepChannel(m_activeBgm, true);
        stepChannel(m_fadingBgm, true);
    }

    void AudioEngine::ReclaimFinishedVoices()
    {
        for (auto it = m_activeSeVoices.begin(); it != m_activeSeVoices.end();)
        {
            XAUDIO2_VOICE_STATE state{};
            if (!it->Voice)
            {
                it = m_activeSeVoices.erase(it);
                continue;
            }
            it->Voice->GetState(&state);
            if (state.BuffersQueued == 0)
            {
                it->Voice->Stop(0);
                it->Voice->DestroyVoice();
                it = m_activeSeVoices.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }

    void AudioEngine::Update(f32 deltaTimeSec)
    {
        if (!m_isInitialized)
        {
            return;
        }

        UpdateBgmCrossfade(deltaTimeSec);
        ReclaimFinishedVoices();

        for (auto& se : m_activeSeVoices)
        {
            if (se.IsSpatial)
            {
                ApplySpatialMatrix(se);
            }
        }
    }
} // namespace Engine::Audio
