#pragma once
#ifndef logH
#define logH
#include "xrCommon/xr_vector.h"
#include "xrCommon/xr_string.h"

// fwd. decl.
template <class T> struct _vector3; typedef _vector3<float> Fvector;
struct Fmatrix;

#define VPUSH(a) ((a).x), ((a).y), ((a).z)

void XRCORE_API __cdecl Msg(pcstr format, ...);

void XRCORE_API Log(pcstr msg);
void XRCORE_API Log(pcstr msg, pcstr dop);
void XRCORE_API Log(pcstr msg, int dop);
void XRCORE_API Log(pcstr msg, unsigned int dop);
void XRCORE_API Log(pcstr msg, long dop);
void XRCORE_API Log(pcstr msg, unsigned long dop);
void XRCORE_API Log(pcstr msg, long long dop);
void XRCORE_API Log(pcstr msg, unsigned long long dop);
void XRCORE_API Log(pcstr msg, float dop);
void XRCORE_API Log(pcstr msg, const Fvector& dop);
void XRCORE_API Log(pcstr msg, const Fmatrix& dop);

void XRCORE_API LogWinErr(pcstr msg, long err_code);

struct LogCallback
{
    typedef void (*Func)(void* context, const char* s);
    Func Log;
    void* Context;

    LogCallback() : Log(nullptr), Context(nullptr) {}
    LogCallback(std::nullptr_t) : Log(nullptr), Context(nullptr) {}
    LogCallback(Func log, void* ctx) : Log(log), Context(ctx) {}
    void operator()(const char* s) { Log(Context, s); }
    operator bool() const { return !!Log; }
};

LogCallback XRCORE_API SetLogCB(const LogCallback& cb);
void XRCORE_API CreateLog(bool no_log = false);
void InitLog();
void CloseLog();
void XRCORE_API FlushLog();
#if defined(XR_PLATFORM_MOBILE)
// Выборочный профиль процессора (console cpu_sample 1 / 0 -> cpu_prof.txt).
XRCORE_API void android_cpu_sample(int on);
// «Чёрный ящик» для разбора вылетов без записи (система закрыла игру, упал драйвер): последние этапы кадра
// в файле, отображённом в память (blackbox.bin) -- он остаётся и после kill -9. xr_mark -- одна запись,
// без системных вызовов; xr_blackbox_report -- записи прошлого запуска в журнал.
XRCORE_API void __cdecl xr_mark(pcstr format, ...);
// Редкое событие (спавн, частицы, постэффект): своё кольцо, этапы кадров его не вытесняют.
XRCORE_API void __cdecl xr_mark_event(pcstr format, ...);
XRCORE_API void xr_blackbox_report();
// Текст прошлого запуска из xr_events.log (там десять последних запусков) или nullptr.
XRCORE_API const char* xr_events_previous_session();
XRCORE_API void xr_events_native_backtrace();
// Безопасный режим модов: открыто ли главное меню (пауза); вылет в это время выключает моды.
XRCORE_API void xr_android_menu_open(bool open);
XRCORE_API void xr_android_menu_crash();
// Сторож зависаний кадра (stall_watch_ms): отметка потока кадра раз за кадр, загрузка (порог 30 с), фон (не следим).
XRCORE_API void xr_stall_beat();
XRCORE_API void xr_stall_loading(bool on);
XRCORE_API void xr_stall_background(bool on);
extern XRCORE_API int g_stall_watch_ms;
#endif
#if defined(XR_PLATFORM_IOS)
// Память iOS: на iOS нет /proc/meminfo и /proc/self/status, защиты от нехватки памяти читали пустоту.
// Свободно до потолка процесса (os_proc_available_memory: сколько ещё можно занять, пока jetsam не закроет игру), МБ;
// -1 -- система не ответила.
XRCORE_API long xr_ios_mem_available_mb();
// Занято процессом (task_vm_info.phys_footprint -- число, по которому работает jetsam), МБ; -1 -- нет ответа.
XRCORE_API long xr_ios_mem_footprint_mb();
#endif

extern XRCORE_API xr_vector<xr_string> LogFile;
extern XRCORE_API bool LogExecCB;

#endif
