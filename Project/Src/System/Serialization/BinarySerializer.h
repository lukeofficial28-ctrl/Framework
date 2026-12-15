#pragma once

#include "System/Core/CoreTypes.h"

#include <istream>
#include <ostream>
#include <string>
#include <type_traits>
#include <vector>

namespace System::Serialization
{
    // Type-safe high-speed binary stream serializer (ported from FrameworkDx12)
    class BinaryWriter final
    {
    public:
        explicit BinaryWriter(std::ostream& stream) noexcept : m_stream(stream) {}

        template <typename T>
        requires (std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>)
        void Write(const T& value)
        {
            m_stream.write(reinterpret_cast<const char*>(&value), static_cast<std::streamsize>(sizeof(T)));
        }

        void WriteString(const std::string& str)
        {
            const u32 len = static_cast<u32>(str.size());
            Write(len);
            if (len > 0)
            {
                m_stream.write(str.data(), static_cast<std::streamsize>(len));
            }
        }

        template <typename T>
        requires (std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>)
        void WriteVector(const std::vector<T>& vec)
        {
            const u32 count = static_cast<u32>(vec.size());
            Write(count);
            if (count > 0)
            {
                m_stream.write(reinterpret_cast<const char*>(vec.data()), static_cast<std::streamsize>(sizeof(T) * count));
            }
        }

        [[nodiscard]] bool IsGood() const noexcept { return m_stream.good(); }

    private:
        std::ostream& m_stream;
    };

    class BinaryReader final
    {
    public:
        explicit BinaryReader(std::istream& stream) noexcept : m_stream(stream) {}

        template <typename T>
        requires (std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>)
        void Read(T& outValue)
        {
            m_stream.read(reinterpret_cast<char*>(&outValue), static_cast<std::streamsize>(sizeof(T)));
        }

        template <typename T>
        requires (std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>)
        [[nodiscard]] T Read()
        {
            T val{};
            Read(val);
            return val;
        }

        void ReadString(std::string& outStr)
        {
            const u32 len = Read<u32>();
            if (!m_stream.good() || len > 16u * 1024u * 1024u)
            {
                outStr.clear();
                m_stream.setstate(std::ios::failbit);
                return;
            }
            outStr.resize(len);
            if (len > 0)
            {
                m_stream.read(outStr.data(), static_cast<std::streamsize>(len));
            }
        }

        [[nodiscard]] std::string ReadString()
        {
            std::string str;
            ReadString(str);
            return str;
        }

        template <typename T>
        requires (std::is_trivially_copyable_v<T> && !std::is_pointer_v<T>)
        void ReadVector(std::vector<T>& outVec)
        {
            const u32 count = Read<u32>();
            if (!m_stream.good() || count > 256u * 1024u * 1024u)
            {
                outVec.clear();
                m_stream.setstate(std::ios::failbit);
                return;
            }
            outVec.resize(count);
            if (count > 0)
            {
                m_stream.read(reinterpret_cast<char*>(outVec.data()), static_cast<std::streamsize>(sizeof(T) * count));
            }
        }

        [[nodiscard]] bool IsGood() const noexcept { return m_stream.good(); }

    private:
        std::istream& m_stream;
    };
} // namespace System::Serialization

