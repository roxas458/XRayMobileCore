#pragma once
#include <cmath>
#include <cstdint>

namespace xrmobile {

inline constexpr std::uint64_t timestampDelta(std::uint64_t end, std::uint64_t begin, unsigned bits) noexcept {
    return bits == 0 || bits > 64 ? 0 : bits == 64 ? end - begin :
        (end - begin) & ((std::uint64_t{1} << bits) - 1);
}

// A modulo delta is only unambiguous when the counter cannot wrap more than
// once between the two timestamps. Reject short counter windows instead of
// reporting plausible but incorrect GPU timings.
inline bool timestampWindowCovers(unsigned bits, double periodNs, double maxIntervalNs) noexcept
{
    if (bits == 0 || bits > 64 || !std::isfinite(periodNs) || !std::isfinite(maxIntervalNs) ||
        periodNs <= 0.0 || maxIntervalNs <= 0.0)
        return false;
    return std::ldexp(periodNs, static_cast<int>(bits)) > maxIntervalNs;
}

}
