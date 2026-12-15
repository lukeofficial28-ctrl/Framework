#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>

namespace Fw
{
    using u8  = std::uint8_t;
    using u16 = std::uint16_t;
    using u32 = std::uint32_t;
    using u64 = std::uint64_t;

    using i8  = std::int8_t;
    using i16 = std::int16_t;
    using i32 = std::int32_t;
    using i64 = std::int64_t;

    using f32 = float;
    using f64 = double;

    inline constexpr u32 kInvalidIndex = (std::numeric_limits<u32>::max)();

    template <typename Tag>
    struct Handle
    {
        u32 Index = kInvalidIndex;
        u32 Generation = 0;

        [[nodiscard]] constexpr bool IsValid() const noexcept
        {
            return Index != kInvalidIndex;
        }

        constexpr bool operator==(const Handle&) const noexcept = default;
    };
} // namespace Fw

namespace System
{
    using namespace Fw;
}
namespace Engine
{
    using namespace Fw;
}
namespace Editor
{
    using namespace Fw;
}
namespace Application
{
    using namespace Fw;
}
