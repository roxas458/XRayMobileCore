// Oblivion Lost Remake: engine-side persistent script table.
//
// The mod's scripts keep their long-lived state in a global table obtained with get_stored_vars()
// (xvars.olr, xvars.arts, xvars.npcs_tasks ...) and expect it to survive save/load. The table
// lives in the Lua registry of the current script engine; it is written next to the save as
// "<save>.xvars" and filled back (in place, so tables already referenced by scripts stay valid)
// when a save is loaded.

#include "pch_script.h"

#include "xrScriptEngine/ScriptExporter.hpp"
#include "xrScriptEngine/script_engine.hpp"

#include <string>

#if defined(XR_PLATFORM_ANDROID)
#include <fcntl.h>
#include <unistd.h>
#endif

void olr_register_extra(lua_State* L);

namespace
{
constexpr const char* kRegistryKey = "olr_stored_vars";

enum XvType : u8
{
    XV_FALSE = 1,
    XV_TRUE,
    XV_NUMBER,
    XV_STRING,
    XV_TABLE,
    XV_END
};

lua_State* script_state() { return GEnv.ScriptEngine ? GEnv.ScriptEngine->lua() : nullptr; }

// Pushes the stored table, creating it when the state has none yet.
void push_stored_table(lua_State* L)
{
    lua_getfield(L, LUA_REGISTRYINDEX, kRegistryKey);
    if (lua_istable(L, -1))
        return;
    lua_pop(L, 1);
    lua_newtable(L);
    lua_pushvalue(L, -1);
    lua_setfield(L, LUA_REGISTRYINDEX, kRegistryKey);
}

// Runs gamedata/scripts/olr_compat.lua once per script state. It needs the base libraries, so it is started by the
// first get_stored_vars() call (the mod's main menu script makes it while loading) instead of from the exporter.
void run_compat_once(lua_State* L)
{
    lua_getfield(L, LUA_REGISTRYINDEX, "olr_compat_done");
    const bool done = lua_toboolean(L, -1) != 0;
    lua_pop(L, 1);
    if (done)
        return;
    lua_pushboolean(L, 1);
    lua_setfield(L, LUA_REGISTRYINDEX, "olr_compat_done");

    if (IReader* r = FS.r_open("$game_scripts$", "olr_compat.lua"))
    {
        if (luaL_loadbuffer(L, static_cast<const char*>(r->pointer()), size_t(r->length()), "olr_compat.lua") != 0 ||
            lua_pcall(L, 0, 0, 0) != 0)
        {
            Msg("! olr_compat.lua: %s", lua_tostring(L, -1));
            lua_pop(L, 1);
        }
        FS.r_close(r);
    }
}

int get_stored_vars_lua(lua_State* L)
{
    run_compat_once(L);
    push_stored_table(L);
    return 1;
}

int vars_table_create_lua(lua_State* L)
{
    lua_newtable(L);
    return 1;
}

void put_u32(std::string& out, u32 v) { out.append(reinterpret_cast<const char*>(&v), sizeof v); }

bool put_value(lua_State* L, int idx, std::string& out, int depth);

void put_table(lua_State* L, int idx, std::string& out, int depth)
{
    if (idx < 0 && idx > LUA_REGISTRYINDEX)
        idx = lua_gettop(L) + idx + 1;
    // count the serialisable pairs first
    u32 count = 0;
    lua_pushnil(L);
    while (lua_next(L, idx))
    {
        const int kt = lua_type(L, -2);
        const int vt = lua_type(L, -1);
        if ((kt == LUA_TNUMBER || kt == LUA_TSTRING) &&
            (vt == LUA_TBOOLEAN || vt == LUA_TNUMBER || vt == LUA_TSTRING || vt == LUA_TTABLE))
            ++count;
        lua_pop(L, 1);
    }
    put_u32(out, count);
    lua_pushnil(L);
    while (lua_next(L, idx))
    {
        const int kt = lua_type(L, -2);
        const int vt = lua_type(L, -1);
        if ((kt == LUA_TNUMBER || kt == LUA_TSTRING) &&
            (vt == LUA_TBOOLEAN || vt == LUA_TNUMBER || vt == LUA_TSTRING || vt == LUA_TTABLE))
        {
            put_value(L, -2, out, depth + 1);
            put_value(L, -1, out, depth + 1);
        }
        lua_pop(L, 1);
    }
}

bool put_value(lua_State* L, int idx, std::string& out, int depth)
{
    if (depth > 32)
    {
        out.push_back(char(XV_FALSE));
        return false;
    }
    switch (lua_type(L, idx))
    {
    case LUA_TBOOLEAN:
        out.push_back(char(lua_toboolean(L, idx) ? XV_TRUE : XV_FALSE));
        return true;
    case LUA_TNUMBER:
    {
        out.push_back(char(XV_NUMBER));
        const double d = lua_tonumber(L, idx);
        out.append(reinterpret_cast<const char*>(&d), sizeof d);
        return true;
    }
    case LUA_TSTRING:
    {
        size_t len = 0;
        const char* s = lua_tolstring(L, idx, &len);
        out.push_back(char(XV_STRING));
        put_u32(out, u32(len));
        out.append(s, len);
        return true;
    }
    case LUA_TTABLE:
        out.push_back(char(XV_TABLE));
        put_table(L, idx, out, depth);
        return true;
    default:
        out.push_back(char(XV_FALSE));
        return false;
    }
}

struct Reader
{
    const u8* p;
    const u8* end;
    bool ok = true;

    bool need(size_t n)
    {
        if (size_t(end - p) < n)
            ok = false;
        return ok;
    }
    u32 u32v()
    {
        u32 v = 0;
        if (need(sizeof v))
        {
            memcpy(&v, p, sizeof v);
            p += sizeof v;
        }
        return v;
    }
};

// Pushes one value; false on a malformed stream.
bool get_value(lua_State* L, Reader& r, int depth);

bool fill_table(lua_State* L, Reader& r, int depth)
{
    const u32 count = r.u32v();
    if (!r.ok || depth > 32)
        return false;
    for (u32 i = 0; i < count; ++i)
    {
        if (!get_value(L, r, depth + 1)) // key
            return false;
        if (!get_value(L, r, depth + 1)) // value
        {
            lua_pop(L, 1);
            return false;
        }
        lua_settable(L, -3);
    }
    return true;
}

bool get_value(lua_State* L, Reader& r, int depth)
{
    if (!r.need(1))
        return false;
    const u8 t = *r.p++;
    switch (t)
    {
    case XV_FALSE: lua_pushboolean(L, 0); return true;
    case XV_TRUE: lua_pushboolean(L, 1); return true;
    case XV_NUMBER:
    {
        double d = 0;
        if (!r.need(sizeof d))
            return false;
        memcpy(&d, r.p, sizeof d);
        r.p += sizeof d;
        lua_pushnumber(L, d);
        return true;
    }
    case XV_STRING:
    {
        const u32 len = r.u32v();
        if (!r.ok || !r.need(len))
            return false;
        lua_pushlstring(L, reinterpret_cast<const char*>(r.p), len);
        r.p += len;
        return true;
    }
    case XV_TABLE:
        lua_newtable(L);
        if (!fill_table(L, r, depth))
        {
            lua_pop(L, 1);
            return false;
        }
        return true;
    default: return false;
    }
}

struct OlrScriptExport
{
    DECLARE_SCRIPT_REGISTER_FUNCTION();
};

void OlrScriptExport::script_register(lua_State* luaState)
{
    olr_register_extra(luaState);
    lua_register(luaState, "get_stored_vars", &get_stored_vars_lua);
    lua_register(luaState, "vars_table_create", &vars_table_create_lua);
}
} // namespace


// True when the loaded data is Oblivion Lost Remake (its scripts expect the mod engine's argument conventions).
bool olr_mode()
{
    static const bool value = !!FS.exist("$game_scripts$", "olr.script");
    return value;
}

// Engine-side scalars of the mod (actor thirst / sleep) live in the stored table so they are saved with the game.
float olr_xvar_get(const char* key, float def)
{
    lua_State* L = script_state();
    if (!L)
        return def;
    push_stored_table(L);
    lua_getfield(L, -1, key);
    const float v = lua_isnumber(L, -1) ? float(lua_tonumber(L, -1)) : def;
    lua_pop(L, 2);
    return v;
}

void olr_xvar_set(const char* key, float v)
{
    lua_State* L = script_state();
    if (!L)
        return;
    push_stored_table(L);
    lua_pushnumber(L, v);
    lua_setfield(L, -2, key);
    lua_pop(L, 1);
}

#if defined(XR_PLATFORM_ANDROID)
// Called from CALifeStorageManager::save/load (next to the weather side file).
void android_xvars_write(pcstr save_file)
{
    lua_State* L = script_state();
    if (!L)
        return;
    std::string blob;
    blob.append("XV01", 4);
    push_stored_table(L);
    put_table(L, -1, blob, 0);
    lua_pop(L, 1);

    string_path path;
    strconcat(sizeof(path), path, save_file, ".xvars");
    if (IWriter* w = FS.w_open(path))
    {
        w->w(blob.data(), u32(blob.size()));
        FS.w_close(w);
    }
}

void android_xvars_read(pcstr save_file)
{
    lua_State* L = script_state();
    if (!L)
        return;
    string_path path;
    strconcat(sizeof(path), path, save_file, ".xvars");
    string_path real;
    if (!FS.open_path(path, real))
        return;
    const int fd = ::open(real, O_RDONLY);
    if (fd < 0)
        return;
    std::string blob;
    char buf[65536];
    ssize_t got;
    while ((got = ::read(fd, buf, sizeof buf)) > 0)
        blob.append(buf, size_t(got));
    ::close(fd);
    if (blob.size() < 8 || memcmp(blob.data(), "XV01", 4) != 0)
        return;

    push_stored_table(L);
    const int tbl = lua_gettop(L);
    // empty it in place: scripts may already hold a reference to the table
    lua_pushnil(L);
    while (lua_next(L, tbl))
    {
        lua_pop(L, 1);
        lua_pushvalue(L, -1);
        lua_pushnil(L);
        lua_settable(L, tbl);
        // restart traversal: removing during lua_next is allowed only for the current key
    }
    Reader r{reinterpret_cast<const u8*>(blob.data()) + 4, reinterpret_cast<const u8*>(blob.data()) + blob.size()};
    lua_newtable(L);
    if (fill_table(L, r, 0))
    {
        lua_pushnil(L);
        while (lua_next(L, -2))
        {
            lua_pushvalue(L, -2);
            lua_pushvalue(L, -2);
            lua_settable(L, tbl);
            lua_pop(L, 1);
        }
        Msg("* xvars: загружено из %s (%zu байт)", path, blob.size());
    }
    else
        Msg("! xvars: файл %s повреждён -- пропущен", path);
    lua_settop(L, tbl - 1);
}
#endif

#if defined(XR_PLATFORM_ANDROID)
// Lua stack of the script that was running when the process crashed (written from the signal handler).
extern XRCORE_API void (*g_crash_lua_stack)(int fd);
extern XRCORE_API void (*g_fatal_lua_stack)();

namespace
{
void write_lua_stack(int fd)
{
    lua_State* L = script_state();
    if (!L)
        return;
    lua_Debug ar;
    for (int level = 0; level < 24 && lua_getstack(L, level, &ar); ++level)
    {
        if (!lua_getinfo(L, "nSl", &ar))
            break;
        char line[400];
        const int len = snprintf(line, sizeof line, "    #%d %s:%d %s\n", level, ar.short_src, ar.currentline,
            ar.name ? ar.name : "?");
        if (len > 0)
            (void)!::write(fd, line, size_t(len));
    }
}

void log_lua_stack()
{
    lua_State* L = script_state();
    if (!L)
        return;
    lua_Debug ar;
    for (int level = 0; level < 24 && lua_getstack(L, level, &ar); ++level)
    {
        if (!lua_getinfo(L, "nSl", &ar))
            break;
        Msg("    #%d %s:%d %s", level, ar.short_src, ar.currentline, ar.name ? ar.name : "?");
    }
}

struct LuaStackHookInstaller
{
    LuaStackHookInstaller()
    {
        g_crash_lua_stack = &write_lua_stack;
        g_fatal_lua_stack = &log_lua_stack;
    }
} g_lua_stack_hook_installer;
} // namespace
#endif
