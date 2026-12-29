#pragma once
#include <cstdint>
namespace xrmobile {
inline constexpr std::uint64_t timestampDelta(std::uint64_t end, std::uint64_t begin, unsigned bits) noexcept {
    return bits == 0 || bits > 64 ? 0 : bits == 64 ? end - begin :
        (end - begin) & ((std::uint64_t{1} << bits) - 1);
}
}
