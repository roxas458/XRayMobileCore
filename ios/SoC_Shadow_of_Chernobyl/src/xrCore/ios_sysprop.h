#pragma once
// iOS: у системных свойств Android (__system_property_get) нет аналога -- значения по умолчанию.
#if !defined(XR_PLATFORM_ANDROID)
#ifndef PROP_VALUE_MAX
#define PROP_VALUE_MAX 92
#endif
static inline int __system_property_get(const char*, char* value)
{
    value[0] = 0;
    return 0;
}
#endif
