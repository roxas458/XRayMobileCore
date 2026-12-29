#pragma once
#include <cstring>
namespace xrmobile {
enum class PassClass : unsigned { Geometry, Lighting, Shadow, Postprocess, Other, Count };
inline PassClass classifyPass(const char* label) noexcept {
    if (!label) return PassClass::Other;
    if (std::strstr(label, "$user$smap_depth")) return PassClass::Shadow;
    if (std::strstr(label, "$user$accum")) return PassClass::Lighting;
    if (std::strstr(label, "$user$position") || std::strstr(label, "$user$normal")) return PassClass::Geometry;
    if (std::strstr(label, "$user$generic") || std::strstr(label, "$user$bloom")) return PassClass::Postprocess;
    return PassClass::Other;
}
}
