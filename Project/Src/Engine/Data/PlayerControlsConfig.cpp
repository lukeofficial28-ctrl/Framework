#include "Engine/Data/PlayerControlsConfig.h"
#include "System/Core/Logger.h"
#include "System/Platform/InputDevice.h"
#include "System/Serialization/JsonCodec.h"

#include <Windows.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>

#include <algorithm>
#include <fstream>
#include <vector>

namespace Engine::Serialization
{
    bool PlayerControlsConfig::Initialize(const std::filesystem::path& projectRoot)
    {
        m_filePath = projectRoot / "Assets" / "Data" / "Config" / "player_controls.json";
        if (!Reload())
        {
            ResetToDefaults();
            Save();
        }
        return true;
    }

    bool PlayerControlsConfig::Reload()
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
        const auto& r = doc.Raw();
        if (!r.IsObject())
        {
            return false;
        }

        if (r.HasMember("bindings") && r["bindings"].IsObject())
        {
            const auto& b = r["bindings"];
            auto readStr = [&](const char* key, std::string& dst)
            {
                if (b.HasMember(key) && b[key].IsString() && b[key].GetStringLength() > 0)
                {
                    dst = b[key].GetString();
                }
            };
            readStr("MoveForward",  m_data.MoveForward);
            readStr("MoveBackward", m_data.MoveBackward);
            readStr("MoveLeft",     m_data.MoveLeft);
            readStr("MoveRight",    m_data.MoveRight);
            readStr("Sprint",       m_data.Sprint);
            readStr("Dodge",        m_data.Dodge);
            readStr("LightAttack",  m_data.LightAttack);
            readStr("HeavyAttack",  m_data.HeavyAttack);
            readStr("LockOn",       m_data.LockOn);
            readStr("Jump",         m_data.Jump);
            readStr("Ultimate",     m_data.Ultimate);
        }

        m_data.CameraSensitivity = std::clamp(doc.GetFloat("cameraSensitivity", m_data.CameraSensitivity), 0.8f, 12.0f);
        m_data.InvertCameraX     = doc.GetBool("invertCameraX", m_data.InvertCameraX);
        m_data.InvertCameraY     = doc.GetBool("invertCameraY", m_data.InvertCameraY);
        m_data.AutoSwitchLockOn  = doc.GetBool("autoSwitchLockOn", m_data.AutoSwitchLockOn);

        ENGINE_LOG_INFO("Controls", "Loaded player_controls.json: " + m_filePath.string());
        return true;
    }

    bool PlayerControlsConfig::Save() const
    {
        if (m_filePath.empty())
        {
            return false;
        }
        std::error_code ec;
        std::filesystem::create_directories(m_filePath.parent_path(), ec);

        rapidjson::StringBuffer sb;
        rapidjson::PrettyWriter<rapidjson::StringBuffer> w(sb);
        w.SetIndent(' ', 2);
        w.StartObject();
        w.Key("bindings");
        w.StartObject();
        w.Key("MoveForward");  w.String(m_data.MoveForward);
        w.Key("MoveBackward"); w.String(m_data.MoveBackward);
        w.Key("MoveLeft");     w.String(m_data.MoveLeft);
        w.Key("MoveRight");    w.String(m_data.MoveRight);
        w.Key("Sprint");       w.String(m_data.Sprint);
        w.Key("Dodge");        w.String(m_data.Dodge);
        w.Key("LightAttack");  w.String(m_data.LightAttack);
        w.Key("HeavyAttack");  w.String(m_data.HeavyAttack);
        w.Key("LockOn");       w.String(m_data.LockOn);
        w.Key("Jump");         w.String(m_data.Jump);
        w.Key("Ultimate");     w.String(m_data.Ultimate);
        w.EndObject();
        w.Key("cameraSensitivity"); w.Double(m_data.CameraSensitivity);
        w.Key("invertCameraX");     w.Bool(m_data.InvertCameraX);
        w.Key("invertCameraY");     w.Bool(m_data.InvertCameraY);
        w.Key("autoSwitchLockOn");  w.Bool(m_data.AutoSwitchLockOn);
        w.EndObject();

        std::ofstream ofs(m_filePath, std::ios::binary | std::ios::trunc);
        if (!ofs.is_open())
        {
            return false;
        }
        ofs.write(sb.GetString(), static_cast<std::streamsize>(sb.GetSize()));
        ENGINE_LOG_INFO("Controls", "Saved player_controls.json: " + m_filePath.string());
        return true;
    }

    void PlayerControlsConfig::ApplyToInput(System::Platform::InputDevice& input) const
    {
        input.SetActionBindings("MoveForward",  { m_data.MoveForward });
        input.SetActionBindings("MoveBackward", { m_data.MoveBackward });
        input.SetActionBindings("MoveLeft",     { m_data.MoveLeft });
        input.SetActionBindings("MoveRight",    { m_data.MoveRight });
        input.SetActionBindings("Sprint",       { m_data.Sprint, "Shift" });
        input.SetActionBindings("Dodge",        { m_data.Dodge, "C" });
        input.SetActionBindings("Attack",       { m_data.LightAttack });
        input.SetActionBindings("LightAttack",  { m_data.LightAttack });
        input.SetActionBindings("HeavyAttack",  { m_data.HeavyAttack });
        input.SetActionBindings("LockOn",       { m_data.LockOn, "F", "Q" });
        input.SetActionBindings("Jump",         { m_data.Jump });
        input.SetActionBindings("Ultimate",     { m_data.Ultimate });
        input.SetActionBindings("Ult",          { m_data.Ultimate });
    }

    std::string PlayerControlsConfig::VKToKeyName(u8 vk)
    {
        if (vk >= 'A' && vk <= 'Z') return std::string(1, static_cast<char>(vk));
        if (vk >= '0' && vk <= '9') return std::string(1, static_cast<char>(vk));
        switch (vk)
        {
        case VK_LBUTTON:  return "LMB";
        case VK_RBUTTON:  return "RMB";
        case VK_MBUTTON:  return "MMB";
        case VK_SPACE:    return "Space";
        case VK_LSHIFT:
        case VK_SHIFT:    return "LShift";
        case VK_RSHIFT:   return "RShift";
        case VK_LCONTROL:
        case VK_CONTROL:  return "LCtrl";
        case VK_LMENU:
        case VK_MENU:     return "LAlt";
        case VK_TAB:      return "Tab";
        case VK_RETURN:   return "Enter";
        case VK_UP:       return "Up";
        case VK_DOWN:     return "Down";
        case VK_LEFT:     return "Left";
        case VK_RIGHT:    return "Right";
        default:          return {};
        }
    }

    bool PlayerControlsConfig::PollAnyPressedKeyName(std::string& outKeyName)
    {
        static constexpr u8 kCandidates[] = {
            VK_LBUTTON, VK_RBUTTON, VK_MBUTTON,
            VK_SPACE, VK_LSHIFT, VK_RSHIFT, VK_LCONTROL, VK_TAB,
            VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT,
            'A','B','C','D','E','F','G','H','I','J','K','L','M',
            'N','O','P','Q','R','S','T','U','V','W','X','Y','Z',
            '0','1','2','3','4','5','6','7','8','9'
        };
        for (u8 vk : kCandidates)
        {
            if ((::GetAsyncKeyState(vk) & 0x8000) != 0)
            {
                const std::string name = VKToKeyName(vk);
                if (!name.empty())
                {
                    outKeyName = name;
                    return true;
                }
            }
        }
        return false;
    }
} // namespace Engine::Serialization
