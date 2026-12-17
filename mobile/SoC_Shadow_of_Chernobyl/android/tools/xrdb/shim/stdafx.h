#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <utility>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef const char* pcstr;
#define IC inline
#define XRCORE_API
#define xr_malloc malloc
#define xr_realloc realloc
#define xr_free(p) free((void*)(p))
#define R_ASSERT(x) do { if (!(x)) { fprintf(stderr, "assert: %s\n", #x); abort(); } } while (0)
#define VERIFY(x) ((void)0)
#include <unistd.h>
#define _read read
#define _write write
