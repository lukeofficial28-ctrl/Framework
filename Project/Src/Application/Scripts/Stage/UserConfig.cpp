#include "Application/Scripts/Stage/UserConfig.h"
#include "Application/Scripts/Camera/GameCamera.h"
#include "Engine/Audio/XAudio2Manager.h"
#include "System/Core/Logger.h"
#include "System/Platform/PlatformWindow.h"
#include "Engine/Rendering/PostProcessPipeline.h"
#include "System/Serialization/JsonCodec.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace Game
{
    void UserConfig::Initialize(const std::filesystem::path& projectRoot)
    {
        m_filePath = projectRoot / "Assets" / "Data" / "Save" / "settings.json";
        if (!Load())
        {
            Save();
        }
    }

    bool UserConfig::Load()
    {
        if (m_filePath.empty() || !std::filesystem::exists(m_filePath))
        {
            return false;
        }

        System::Serialization::JsonDocument doc;
        if (!doc.LoadFromFile(m_filePath))
        {
            return false;
        }

        const std::string langStr = doc.GetString("language", "ja");
        m_data.Language         = (langStr == "en" || langStr == "EN") ? GameLanguage::English : GameLanguage::Japanese;
        m_data.HUDScale         = std::clamp(doc.GetFloat("hudScale", m_data.HUDScale), 0.80f, 1.25f);
        m_data.ShowControlHints = doc.GetBool("showControlHints", m_data.ShowControlHints);

        m_data.MasterVolume     = std::clamp(doc.GetFloat("masterVolume", m_data.MasterVolume), 0.0f, 1.0f);
        m_data.BGMVolume        = std::clamp(doc.GetFloat("bgmVolume", m_data.BGMVolume), 0.0f, 1.0f);
        m_data.SEVolume         = std::clamp(doc.GetFloat("seVolume", m_data.SEVolume), 0.0f, 1.0f);
        m_data.BloomEnabled     = doc.GetBool("bloomEnabled", m_data.BloomEnabled);
        m_data.BloomIntensity   = std::clamp(doc.GetFloat("bloomIntensity", m_data.BloomIntensity), 0.0f, 2.0f);
        m_data.FXAAEnabled      = doc.GetBool("fxaaEnabled", m_data.FXAAEnabled);
        m_data.Fullscreen       = doc.GetBool("fullscreen", m_data.Fullscreen);
        m_data.CameraSensX      = std::clamp(doc.GetFloat("cameraSensX", m_data.CameraSensX), 0.001f, 0.020f);
        m_data.CameraSensY      = std::clamp(doc.GetFloat("cameraSensY", m_data.CameraSensY), 0.001f, 0.020f);
        m_data.BaseFOV          = std::clamp(doc.GetFloat("baseFOV", m_data.BaseFOV), 48.0f, 80.0f);
        m_data.InvertX          = doc.GetBool("invertX", m_data.InvertX);
        m_data.InvertY          = doc.GetBool("invertY", m_data.InvertY);
        m_data.EnableDynamicFOV = doc.GetBool("enableDynamicFOV", m_data.EnableDynamicFOV);

        ENGINE_LOG_INFO("UserConfig", "Loaded saved settings from: " + m_filePath.string());
        return true;
    }

    bool UserConfig::Save() const
    {
        if (m_filePath.empty())
        {
            return false;
        }

        std::error_code ec;
        std::filesystem::create_directories(m_filePath.parent_path(), ec);

        std::ostringstream oss;
        oss << std::fixed << std::setprecision(4);
        oss << "{\n"
            << "  \"schemaVersion\": 2,\n"
            << "  \"language\": \""       << (m_data.Language == GameLanguage::English ? "en" : "ja") << "\",\n"
            << "  \"hudScale\": "         << m_data.HUDScale << ",\n"
            << "  \"showControlHints\": " << (m_data.ShowControlHints ? "true" : "false") << ",\n"
            << "  \"masterVolume\": "     << m_data.MasterVolume << ",\n"
            << "  \"bgmVolume\": "        << m_data.BGMVolume << ",\n"
            << "  \"seVolume\": "         << m_data.SEVolume << ",\n"
            << "  \"bloomEnabled\": "     << (m_data.BloomEnabled ? "true" : "false") << ",\n"
            << "  \"bloomIntensity\": "   << m_data.BloomIntensity << ",\n"
            << "  \"fxaaEnabled\": "      << (m_data.FXAAEnabled ? "true" : "false") << ",\n"
            << "  \"fullscreen\": "       << (m_data.Fullscreen ? "true" : "false") << ",\n"
            << "  \"cameraSensX\": "      << m_data.CameraSensX << ",\n"
            << "  \"cameraSensY\": "      << m_data.CameraSensY << ",\n"
            << "  \"baseFOV\": "          << m_data.BaseFOV << ",\n"
            << "  \"invertX\": "          << (m_data.InvertX ? "true" : "false") << ",\n"
            << "  \"invertY\": "          << (m_data.InvertY ? "true" : "false") << ",\n"
            << "  \"enableDynamicFOV\": " << (m_data.EnableDynamicFOV ? "true" : "false") << "\n"
            << "}\n";

        std::ofstream ofs(m_filePath, std::ios::binary | std::ios::trunc);
        if (!ofs)
        {
            ENGINE_LOG_WARN("UserConfig", "Failed to save settings to: " + m_filePath.string());
            return false;
        }
        ofs << oss.str();
        ENGINE_LOG_INFO("UserConfig", "Saved user settings to: " + m_filePath.string());
        return true;
    }

    void UserConfig::CaptureFromSystems(
        const Engine::Audio::AudioManager& audio,
        const Engine::Rendering::PostProcessSystem& postProcess,
        const System::Platform::PlatformWindow& window,
        const GameCamera& camera) noexcept
    {
        m_data.MasterVolume     = audio.GetMasterVolume();
        m_data.BGMVolume        = audio.GetBGMVolume();
        m_data.SEVolume         = audio.GetSEVolume();
        const auto& pp          = postProcess.GetSettings();
        m_data.BloomEnabled     = pp.BloomEnabled;
        m_data.BloomIntensity   = pp.BloomIntensity;
        m_data.FXAAEnabled      = pp.FXAAEnabled;
        m_data.Fullscreen       = window.IsFullscreen();
        m_data.CameraSensX      = camera.SensitivityX;
        m_data.CameraSensY      = camera.SensitivityY;
        m_data.BaseFOV          = camera.BaseFOVDegrees;
        m_data.InvertX          = camera.InvertX;
        m_data.InvertY          = camera.InvertY;
        m_data.EnableDynamicFOV = camera.EnableDynamicFOV;
    }

    void UserConfig::ApplyToSystems(
        Engine::Audio::AudioManager& audio,
        Engine::Rendering::PostProcessSystem& postProcess,
        System::Platform::PlatformWindow& window,
        GameCamera& camera,
        bool applyFullscreen) const
    {
        audio.SetMasterVolume(m_data.MasterVolume);
        audio.SetBGMVolume(m_data.BGMVolume);
        audio.SetSEVolume(m_data.SEVolume);

        auto& pp            = postProcess.GetSettings();
        pp.BloomEnabled     = m_data.BloomEnabled;
        pp.BloomIntensity   = m_data.BloomIntensity;
        pp.FXAAEnabled      = m_data.FXAAEnabled;

        camera.SensitivityX     = m_data.CameraSensX;
        camera.SensitivityY     = m_data.CameraSensY;
        camera.BaseFOVDegrees   = m_data.BaseFOV;
        camera.InvertX          = m_data.InvertX;
        camera.InvertY          = m_data.InvertY;
        camera.EnableDynamicFOV = m_data.EnableDynamicFOV;

        if (applyFullscreen && window.IsFullscreen() != m_data.Fullscreen)
        {
            window.SetFullscreen(m_data.Fullscreen);
        }
    }
} // namespace Game
