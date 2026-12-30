#include "../src/xrCore/Threading/TaskManagerThreadCount.hpp"

static_assert(xrmobile::taskHardwareThreadCount(0) == 1);
static_assert(xrmobile::taskHardwareThreadCount(1) == 1);
static_assert(xrmobile::taskHardwareThreadCount(8) == 8);
static_assert(xrmobile::taskWorkerThreadCount(0, 1) == 0);
static_assert(xrmobile::taskWorkerThreadCount(1, 1) == 0);
static_assert(xrmobile::taskWorkerThreadCount(2, 1) == 1);
static_assert(xrmobile::taskWorkerThreadCount(8, 1) == 7);
static_assert(xrmobile::taskWorkerThreadCount(0, 0) == 1);
static_assert(xrmobile::taskAffinityCpuCount(-1) == 0);
static_assert(xrmobile::taskAffinityCpuCount(0) == 0);
static_assert(xrmobile::taskAffinityCpuCount(1) == 1);
static_assert(xrmobile::taskAffinityCpuCount(64) == 64);
static_assert(xrmobile::taskAffinityCpuCount(128) == 64);

int main()
{
    return 0;
}
