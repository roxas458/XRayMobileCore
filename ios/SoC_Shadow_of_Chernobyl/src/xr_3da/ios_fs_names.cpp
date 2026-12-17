// iOS: the cp1251 <-> UTF-8 file name bridge of android_fs_names.cpp.
//
// APFS, like Android's file systems, only takes valid UTF-8 names, while the
// engine spells Cyrillic in windows-1251 (save names, the device name in the
// save prefix). Android hooks the libc calls with the linker's --wrap, which
// ld64 does not have. On Darwin the same effect comes for free: a function
// defined in the executable takes precedence over libSystem's for every
// reference the static linker resolves -- the engine, SDL, OpenAL -- and the
// libSystem originals are reached through dlsym(RTLD_NEXT). System frameworks
// call libSystem directly and are not affected.
//
// The conversion code itself is android_fs_names.cpp, unchanged: its
// __real_* calls are pointed at the libSystem originals, its __wrap_*
// functions are what the public names below forward to.

#include <dlfcn.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

// Darwin has no O_TMPFILE. Defined as O_CREAT, the extra test in the Android
// code becomes a repeat of the O_CREAT one: the mode argument is read exactly
// when it was passed.
#define O_TMPFILE O_CREAT

#define __real_fopen xr_real_fopen
#define __real_open xr_real_open
#define __real_openat xr_real_openat
#define __real_stat xr_real_stat
#define __real_access xr_real_access
#define __real_rename xr_real_rename
#define __real_unlink xr_real_unlink
#define __real_mkdir xr_real_mkdir
#define __real_rmdir xr_real_rmdir
#define __real_utimensat xr_real_utimensat
#define __real_opendir xr_real_opendir
#define __real_readdir xr_real_readdir
#include "android_fs_names.cpp"

namespace
{
template <typename F>
F libsystem(const char* name)
{
    static_assert(sizeof(F) == sizeof(void*));
    return reinterpret_cast<F>(dlsym(RTLD_NEXT, name));
}
} // namespace

extern "C" {
FILE* xr_real_fopen(const char* p, const char* m)
{
    static const auto f = libsystem<FILE* (*)(const char*, const char*)>("fopen");
    return f(p, m);
}
int xr_real_open(const char* p, int flags, ...)
{
    static const auto f = libsystem<int (*)(const char*, int, ...)>("open");
    int mode = 0;
    if (flags & O_CREAT) { va_list a; va_start(a, flags); mode = va_arg(a, int); va_end(a); }
    return f(p, flags, mode);
}
int xr_real_openat(int d, const char* p, int flags, ...)
{
    static const auto f = libsystem<int (*)(int, const char*, int, ...)>("openat");
    int mode = 0;
    if (flags & O_CREAT) { va_list a; va_start(a, flags); mode = va_arg(a, int); va_end(a); }
    return f(d, p, flags, mode);
}
int xr_real_stat(const char* p, struct stat* s)
{
    static const auto f = libsystem<int (*)(const char*, struct stat*)>("stat");
    return f(p, s);
}
int xr_real_access(const char* p, int m)
{
    static const auto f = libsystem<int (*)(const char*, int)>("access");
    return f(p, m);
}
int xr_real_rename(const char* a, const char* b)
{
    static const auto f = libsystem<int (*)(const char*, const char*)>("rename");
    return f(a, b);
}
int xr_real_unlink(const char* p)
{
    static const auto f = libsystem<int (*)(const char*)>("unlink");
    return f(p);
}
int xr_real_mkdir(const char* p, mode_t m)
{
    static const auto f = libsystem<int (*)(const char*, mode_t)>("mkdir");
    return f(p, m);
}
int xr_real_rmdir(const char* p)
{
    static const auto f = libsystem<int (*)(const char*)>("rmdir");
    return f(p);
}
int xr_real_utimensat(int d, const char* p, const struct timespec t[2], int fl)
{
    static const auto f = libsystem<int (*)(int, const char*, const struct timespec*, int)>("utimensat");
    return f(d, p, t, fl);
}
DIR* xr_real_opendir(const char* p)
{
    static const auto f = libsystem<DIR* (*)(const char*)>("opendir");
    return f(p);
}
struct dirent* xr_real_readdir(DIR* d)
{
    static const auto f = libsystem<struct dirent* (*)(DIR*)>("readdir");
    return f(d);
}

// The public names: every reference in the executable binds here.
FILE* fopen(const char* p, const char* m) { return __wrap_fopen(p, m); }
int open(const char* p, int flags, ...)
{
    int mode = 0;
    if (flags & O_CREAT) { va_list a; va_start(a, flags); mode = va_arg(a, int); va_end(a); }
    return __wrap_open(p, flags, mode);
}
int openat(int d, const char* p, int flags, ...)
{
    int mode = 0;
    if (flags & O_CREAT) { va_list a; va_start(a, flags); mode = va_arg(a, int); va_end(a); }
    return __wrap_openat(d, p, flags, mode);
}
int stat(const char* p, struct stat* s) { return __wrap_stat(p, s); }
int access(const char* p, int m) { return __wrap_access(p, m); }
int rename(const char* a, const char* b) { return __wrap_rename(a, b); }
int unlink(const char* p) { return __wrap_unlink(p); }
int mkdir(const char* p, mode_t m) { return __wrap_mkdir(p, m); }
int rmdir(const char* p) { return __wrap_rmdir(p); }
int utimensat(int d, const char* p, const struct timespec t[2], int fl) { return __wrap_utimensat(d, p, t, fl); }
DIR* opendir(const char* p) { return __wrap_opendir(p); }
struct dirent* readdir(DIR* d) { return __wrap_readdir(d); }
}
