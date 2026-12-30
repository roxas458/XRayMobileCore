////////////////////////////////////////////////////////////////////////////
//	Module 		: script_process.cpp
//	Created 	: 19.09.2003
//  Modified 	: 29.06.2004
//	Author		: Dmitriy Iassenev
//	Description : Script process class
////////////////////////////////////////////////////////////////////////////

#include "pch.hpp"
#include "script_engine.hpp"
#include "script_process.hpp"
#include "script_thread.hpp"
#include "Common/object_broker.h"
#if defined(XR_PLATFORM_IOS)
#include <chrono>
#endif

string4096 g_ca_stdout; // XXX: allocate dynamically for each CScriptEngine instance

CScriptProcess::CScriptProcess(CScriptEngine* scriptEngine, shared_str name, shared_str scripts) : m_name(name)
{
    this->scriptEngine = scriptEngine;
#ifdef DEBUG
    Msg("* Initializing %s script process", m_name.c_str());
#endif
    string256 I;
    for (u32 i = 0, n = _GetItemCount(scripts.c_str()); i < n; i++)
        add_script(_GetItem(scripts.c_str(), i, I), false, false);
    m_iterator = 0;
}

CScriptProcess::~CScriptProcess() { delete_data(m_scripts); }
void CScriptProcess::run_scripts()
{
    while (!m_scripts_to_run.empty())
    {
        cpcstr I = m_scripts_to_run.back().m_script_name;
        const bool do_string = m_scripts_to_run.back().m_do_string;
        const bool reload = m_scripts_to_run.back().m_reload;
        pstr S = xr_strdup(I);
        m_scripts_to_run.pop_back();

        CScriptThread* script = scriptEngine->CreateScriptThread(S, do_string, reload);
        xr_free(S);

        if (script && script->active())
            m_scripts.push_back(script);
        else
            xr_delete(script);
    }
}

// Oles:
// changed to process one script per-frame
// changed log-output to stack-based buffer (avoid persistent 4K storage)
void CScriptProcess::update()
{
#ifdef DBG_DISABLE_SCRIPTS
    m_scripts_to_run.clear();
    return;
#else
#if defined(XR_PLATFORM_IOS)
    // Report slow scheduler updates, including script startup, without timing every Lua instruction.
    struct UpdateTimer
    {
        std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        ~UpdateTimer()
        {
            const double ms = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - start).count();
            if (ms >= 20.0)
                Msg("* iOS Lua scheduler: slow update %.2f ms", ms);
        }
    } updateTimer;
#endif
    run_scripts();
    if (m_scripts.empty())
        return;
    // update script
    g_ca_stdout[0] = 0;
    u32 _id = ++m_iterator % m_scripts.size();
    if (!m_scripts[_id]->update())
    {
        xr_delete(m_scripts[_id]);
        m_scripts.erase(m_scripts.begin() + _id);
        --m_iterator; // try to avoid skipping
    }
    if (g_ca_stdout[0])
    {
        fputc(0, stderr);
        scriptEngine->script_log(LuaMessageType::Info, "%s", g_ca_stdout);
        fflush(stderr);
    }
#if defined(XR_PLATFORM_IOS) && !defined(DEBUG)
    // Run on the existing Lua owner thread; never collect from a worker.
    static thread_local std::chrono::steady_clock::time_point lastExtraGC{};
    const auto now = std::chrono::steady_clock::now();
    if (now - updateTimer.start < std::chrono::milliseconds(2) &&
        now - lastExtraGC >= std::chrono::milliseconds(100))
    {
        lastExtraGC = now;
        lua_State* state = scriptEngine->lua();
        if (!state)
            return;
        const int heapKb = lua_gc(state, LUA_GCCOUNT, 0);
        // Step size is a work hint, not a hard time limit. Keep automatic GC enabled.
        if (heapKb >= 64 * 1024)
            lua_gc(state, LUA_GCSTEP, heapKb >= 128 * 1024 ? 8 : 2);
    }
#elif defined(DEBUG)
    try
    {
#pragma todo("Dima cant find this function 'lua_setgcthreshold' ")
        lua_gc(scriptEngine->lua(), LUA_GCSTEP, 0);
    }
    catch (...)
    {
    }
#endif
#endif
}

void CScriptProcess::add_script(LPCSTR script_name, bool do_string, bool reload)
{
    m_scripts_to_run.emplace_back(script_name, do_string, reload);
}
