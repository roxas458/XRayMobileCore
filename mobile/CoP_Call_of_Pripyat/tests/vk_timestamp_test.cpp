#include "../src/Layers/xrRenderVK/vkTimestampMath.h"
#include <cassert>

using xrmobile::timestampDelta;
using xrmobile::timestampWindowCovers;

static_assert(timestampDelta(3, 250, 8) == 9);
static_assert(timestampDelta(2, UINT64_MAX, 64) == 3);
static_assert(timestampDelta(20, 10, 32) == 10);
static_assert(timestampDelta(20, 10, 0) == 0);
static_assert(timestampDelta(20, 10, 65) == 0);

int main()
{
    constexpr double oneSecondNs = 1'000'000'000.0;
    assert(!timestampWindowCovers(8, 1.0, oneSecondNs));
    assert(timestampWindowCovers(32, 1.0, oneSecondNs));
    assert(timestampWindowCovers(24, 100.0, oneSecondNs));
    assert(timestampWindowCovers(64, 1.0, oneSecondNs));
    assert(!timestampWindowCovers(32, 1.0, 5'000'000'000.0));
    assert(!timestampWindowCovers(32, 0.0, oneSecondNs));
    assert(!timestampWindowCovers(65, 1.0, oneSecondNs));
}
