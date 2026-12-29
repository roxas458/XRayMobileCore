#include "../src/Layers/xrRenderVK/vkTimestampMath.h"
using xrmobile::timestampDelta;
static_assert(timestampDelta(3, 250, 8)==9);
static_assert(timestampDelta(2, UINT64_MAX, 64)==3);
static_assert(timestampDelta(20, 10, 32)==10);
static_assert(timestampDelta(20, 10, 0)==0);
static_assert(timestampDelta(20, 10, 65)==0);
int main() {}
