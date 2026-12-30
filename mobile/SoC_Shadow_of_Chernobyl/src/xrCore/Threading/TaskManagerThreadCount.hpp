/*
    Copyright (c) 2014-2021 OpenXRay

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/
#pragma once

namespace xrmobile
{
constexpr unsigned int taskHardwareThreadCount(unsigned int reportedThreadCount) noexcept
{
    return reportedThreadCount != 0 ? reportedThreadCount : 1u;
}

constexpr unsigned int taskWorkerThreadCount(unsigned int hardwareThreadCount,
                                             unsigned int reservedThreadCount) noexcept
{
    const unsigned int normalizedThreadCount = taskHardwareThreadCount(hardwareThreadCount);
    return normalizedThreadCount > reservedThreadCount
        ? normalizedThreadCount - reservedThreadCount
        : 0u;
}

constexpr unsigned int taskAffinityCpuCount(long configuredCpuCount) noexcept
{
    if (configuredCpuCount <= 0)
        return 0u;

    return configuredCpuCount > 64 ? 64u : static_cast<unsigned int>(configuredCpuCount);
}
} // namespace xrmobile
