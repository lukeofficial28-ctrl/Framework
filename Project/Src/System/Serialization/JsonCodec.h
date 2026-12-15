#pragma once

#include "System/Core/CoreTypes.h"

#include <rapidjson/document.h>
#include <filesystem>
#include <string>
#include <string_view>

namespace System::Serialization
{
    class JsonDocument final
    {
    public:
        JsonDocument();

        bool LoadFromFile(const std::filesystem::path& path);
        bool SaveToFile(const std::filesystem::path& path, bool pretty = true) const;

        [[nodiscard]] rapidjson::Document& Raw() noexcept { return m_document; }
        [[nodiscard]] const rapidjson::Document& Raw() const noexcept { return m_document; }

        [[nodiscard]] std::string GetString(std::string_view key, std::string_view defaultValue = "") const;
        [[nodiscard]] i32 GetInt(std::string_view key, i32 defaultValue = 0) const;
        [[nodiscard]] u32 GetUInt(std::string_view key, u32 defaultValue = 0) const;
        [[nodiscard]] f32 GetFloat(std::string_view key, f32 defaultValue = 0.0f) const;
        [[nodiscard]] bool GetBool(std::string_view key, bool defaultValue = false) const;

        void SetString(std::string_view key, std::string_view value);
        void SetInt(std::string_view key, i32 value);
        void SetUInt(std::string_view key, u32 value);
        void SetFloat(std::string_view key, f32 value);
        void SetBool(std::string_view key, bool value);

    private:
        rapidjson::Document m_document;
    };
} // namespace System::Serialization

