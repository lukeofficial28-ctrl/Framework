#include "System/Serialization/JsonCodec.h"
#include "System/Core/Logger.h"

#include <rapidjson/error/en.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>
#include <rapidjson/writer.h>

#include <fstream>
#include <sstream>

namespace System::Serialization
{
    JsonDocument::JsonDocument()
    {
        m_document.SetObject();
    }

    bool JsonDocument::LoadFromFile(const std::filesystem::path& path)
    {
        std::ifstream ifs(path, std::ios::in | std::ios::binary);
        if (!ifs.is_open())
        {
            ENGINE_LOG_WARN("Serialization", "Could not open JSON file: " + path.string());
            return false;
        }

        std::ostringstream oss;
        oss << ifs.rdbuf();
        const std::string content = oss.str();

        m_document.Parse(content.c_str(), content.size());
        if (m_document.HasParseError())
        {
            const std::string err = std::string("JSON parse error in ") + path.string() +
                " at offset " + std::to_string(m_document.GetErrorOffset()) + ": " +
                rapidjson::GetParseError_En(m_document.GetParseError());
            ENGINE_LOG_ERROR("Serialization", err);
            m_document.SetObject();
            return false;
        }

        if (!m_document.IsObject())
        {
            ENGINE_LOG_ERROR("Serialization", "JSON root is not an object: " + path.string());
            m_document.SetObject();
            return false;
        }

        return true;
    }

    bool JsonDocument::SaveToFile(const std::filesystem::path& path, bool pretty) const
    {
        std::error_code ec;
        if (path.has_parent_path())
        {
            std::filesystem::create_directories(path.parent_path(), ec);
        }

        rapidjson::StringBuffer buffer;
        if (pretty)
        {
            rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
            writer.SetIndent(' ', 2);
            m_document.Accept(writer);
        }
        else
        {
            rapidjson::Writer<rapidjson::StringBuffer> writer(buffer);
            m_document.Accept(writer);
        }

        std::ofstream ofs(path, std::ios::out | std::ios::binary | std::ios::trunc);
        if (!ofs.is_open())
        {
            ENGINE_LOG_ERROR("Serialization", "Failed to write JSON file: " + path.string());
            return false;
        }

        ofs.write(buffer.GetString(), static_cast<std::streamsize>(buffer.GetSize()));
        return ofs.good();
    }

    std::string JsonDocument::GetString(std::string_view key, std::string_view defaultValue) const
    {
        const auto it = m_document.FindMember(rapidjson::StringRef(key.data(), key.size()));
        if (it != m_document.MemberEnd() && it->value.IsString())
        {
            return std::string(it->value.GetString(), it->value.GetStringLength());
        }
        return std::string(defaultValue);
    }

    i32 JsonDocument::GetInt(std::string_view key, i32 defaultValue) const
    {
        const auto it = m_document.FindMember(rapidjson::StringRef(key.data(), key.size()));
        if (it != m_document.MemberEnd() && it->value.IsInt())
        {
            return it->value.GetInt();
        }
        return defaultValue;
    }

    u32 JsonDocument::GetUInt(std::string_view key, u32 defaultValue) const
    {
        const auto it = m_document.FindMember(rapidjson::StringRef(key.data(), key.size()));
        if (it != m_document.MemberEnd() && it->value.IsUint())
        {
            return it->value.GetUint();
        }
        return defaultValue;
    }

    f32 JsonDocument::GetFloat(std::string_view key, f32 defaultValue) const
    {
        const auto it = m_document.FindMember(rapidjson::StringRef(key.data(), key.size()));
        if (it != m_document.MemberEnd() && it->value.IsNumber())
        {
            return it->value.GetFloat();
        }
        return defaultValue;
    }

    bool JsonDocument::GetBool(std::string_view key, bool defaultValue) const
    {
        const auto it = m_document.FindMember(rapidjson::StringRef(key.data(), key.size()));
        if (it != m_document.MemberEnd() && it->value.IsBool())
        {
            return it->value.GetBool();
        }
        return defaultValue;
    }

    void JsonDocument::SetString(std::string_view key, std::string_view value)
    {
        auto& alloc = m_document.GetAllocator();
        rapidjson::Value k(key.data(), static_cast<rapidjson::SizeType>(key.size()), alloc);
        rapidjson::Value v(value.data(), static_cast<rapidjson::SizeType>(value.size()), alloc);
        if (m_document.HasMember(k))
        {
            m_document[k] = v;
        }
        else
        {
            m_document.AddMember(k, v, alloc);
        }
    }

    void JsonDocument::SetInt(std::string_view key, i32 value)
    {
        auto& alloc = m_document.GetAllocator();
        rapidjson::Value k(key.data(), static_cast<rapidjson::SizeType>(key.size()), alloc);
        if (m_document.HasMember(k))
        {
            m_document[k].SetInt(value);
        }
        else
        {
            m_document.AddMember(k, rapidjson::Value(value), alloc);
        }
    }

    void JsonDocument::SetUInt(std::string_view key, u32 value)
    {
        auto& alloc = m_document.GetAllocator();
        rapidjson::Value k(key.data(), static_cast<rapidjson::SizeType>(key.size()), alloc);
        if (m_document.HasMember(k))
        {
            m_document[k].SetUint(value);
        }
        else
        {
            m_document.AddMember(k, rapidjson::Value(value), alloc);
        }
    }

    void JsonDocument::SetFloat(std::string_view key, f32 value)
    {
        auto& alloc = m_document.GetAllocator();
        rapidjson::Value k(key.data(), static_cast<rapidjson::SizeType>(key.size()), alloc);
        if (m_document.HasMember(k))
        {
            m_document[k].SetFloat(value);
        }
        else
        {
            m_document.AddMember(k, rapidjson::Value(value), alloc);
        }
    }

    void JsonDocument::SetBool(std::string_view key, bool value)
    {
        auto& alloc = m_document.GetAllocator();
        rapidjson::Value k(key.data(), static_cast<rapidjson::SizeType>(key.size()), alloc);
        if (m_document.HasMember(k))
        {
            m_document[k].SetBool(value);
        }
        else
        {
            m_document.AddMember(k, rapidjson::Value(value), alloc);
        }
    }
} // namespace System::Serialization
