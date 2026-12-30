////////////////////////////////////////////////////////////////////////////
//	Module 		: script_reader_script.cpp
//	Created 	: 05.10.2004
//  Modified 	: 05.10.2004
//	Author		: Dmitriy Iassenev
//	Description : Script reader
////////////////////////////////////////////////////////////////////////////

#include "pch_script.h"
#include "base_client_classes_wrappers.h"
#include <luabind/detail/class_registry.hpp>
#include <luabind/detail/class_rep.hpp>
#include <luabind/detail/object_rep.hpp>
#include <luabind/detail/conversion_policies/pointer_converter.hpp>
#include <cmath>
#include <cstring>
#include <limits>

// Release defines LUABIND_NO_EXCEPTIONS. Do not throw C++ exceptions from
// reader callbacks: Lua pcall cannot catch those in that configuration.
// Register plain Lua C functions on the existing luabind class. All objects
// alive across luaL_error are trivial (Lua may unwind or longjmp).
namespace
{
template <typename T>
T* checked_object(lua_State* L, int index)
{
    auto* rep = luabind::detail::get_instance(L, index);
    if (rep && !rep->is_const())
    {
        const auto instance = rep->get_instance(luabind::detail::registered_class<T>::id);
        if (instance.first && instance.second >= 0)
            return static_cast<T*>(instance.first);
    }
    luaL_argerror(L, index, "invalid reader or vector object");
    return nullptr;
}

void reader_need(lua_State* L, const IReader* reader, size_t count)
{
    if (reader->tell() > reader->length() || count > reader->length() - reader->tell())
    {
        Msg("! Lua reader bounds: offset=%llu length=%llu requested=%llu",
            (unsigned long long)reader->tell(), (unsigned long long)reader->length(),
            (unsigned long long)count);
        luaL_error(L, "reader: read beyond end of data");
    }
}

size_t checked_count(lua_State* L, int index)
{
    const lua_Number value = luaL_checknumber(L, index);
    if (!std::isfinite(value) || value < 0 || std::floor(value) != value ||
        value >= std::ldexp(lua_Number(1), std::numeric_limits<size_t>::digits))
    {
        luaL_argerror(L, index, "expected nonnegative integral byte offset");
        return 0;
    }
    return static_cast<size_t>(value);
}

template <size_t Bytes, auto Read>
int read_number(lua_State* L)
{
    auto* reader = checked_object<IReader>(L, 1);
    reader_need(L, reader, Bytes);
    lua_pushnumber(L, static_cast<lua_Number>((reader->*Read)()));
    return 1;
}

template <size_t Bytes, auto Read>
int read_vector(lua_State* L)
{
    auto* reader = checked_object<IReader>(L, 1);
    auto* out = checked_object<Fvector>(L, 2);
    reader_need(L, reader, Bytes);
    (reader->*Read)(*out);
    return 0;
}

template <size_t Bytes, auto Read>
int read_quantized(lua_State* L)
{
    auto* reader = checked_object<IReader>(L, 1);
    const float minimum = static_cast<float>(luaL_checknumber(L, 2));
    const float maximum = static_cast<float>(luaL_checknumber(L, 3));
    if (!std::isfinite(minimum) || !std::isfinite(maximum) ||
        maximum < minimum || !std::isfinite(maximum - minimum) ||
        (Bytes == 2 && maximum - minimum > std::numeric_limits<float>::max() / 65535.f))
        return luaL_error(L, "reader: invalid quantized range");
    reader_need(L, reader, Bytes);
    lua_pushnumber(L, (reader->*Read)(minimum, maximum));
    return 1;
}

int read_bool(lua_State* L)
{
    auto* reader = checked_object<IReader>(L, 1);
    reader_need(L, reader, 1);
    lua_pushboolean(L, reader->r_u8() != 0);
    return 1;
}

int read_string(lua_State* L)
{
    auto* reader = checked_object<IReader>(L, 1);
    reader_need(L, reader, 1);
    const auto* begin = static_cast<const char*>(reader->pointer());
    const auto* end = static_cast<const char*>(std::memchr(begin, 0,
        reader->length() - reader->tell()));
    if (!end)
    {
        Msg("! Lua reader: unterminated string at offset=%llu",
            (unsigned long long)reader->tell());
        return luaL_error(L, "reader: unterminated string");
    }
    const size_t length = static_cast<size_t>(end - begin);
    // Lua copies the bytes; do not return a pointer into a temporary shared_str.
    lua_pushlstring(L, begin, length);
    reader->advance(length + 1);
    return 1;
}

int read_seek(lua_State* L)
{
    auto* reader = checked_object<IReader>(L, 1);
    const size_t pos = checked_count(L, 2);
    if (pos > reader->length())
        return luaL_error(L, "reader: invalid seek");
    reader->seek(pos);
    return 0;
}

int read_advance(lua_State* L)
{
    auto* reader = checked_object<IReader>(L, 1);
    const size_t count = checked_count(L, 2);
    reader_need(L, reader, count);
    reader->advance(count);
    return 0;
}

int read_elapsed(lua_State* L)
{
    const auto* reader = checked_object<IReader>(L, 1);
    reader_need(L, reader, 0);
    lua_pushnumber(L, static_cast<lua_Number>(reader->length() - reader->tell()));
    return 1;
}

int read_tell(lua_State* L)
{
    lua_pushnumber(L, static_cast<lua_Number>(checked_object<IReader>(L, 1)->tell()));
    return 1;
}

int read_eof(lua_State* L)
{
    const auto* reader = checked_object<IReader>(L, 1);
    lua_pushboolean(L, reader->tell() >= reader->length());
    return 1;
}

const luaL_Reg reader_methods[] = {
    {"r_seek", read_seek}, {"r_tell", read_tell},
    {"r_vec3", read_vector<12, &IReader::r_fvector3>},
    {"r_bool", read_bool},
    {"r_float", read_number<4, &IReader::r_float>},
    {"r_u64", read_number<8, &IReader::r_u64>},
    {"r_s64", read_number<8, &IReader::r_s64>},
    {"r_u32", read_number<4, &IReader::r_u32>},
    {"r_s32", read_number<4, &IReader::r_s32>},
    {"r_u16", read_number<2, &IReader::r_u16>},
    {"r_s16", read_number<2, &IReader::r_s16>},
    {"r_u8", read_number<1, &IReader::r_u8>},
    {"r_s8", read_number<1, &IReader::r_s8>},
    {"r_float_q16", read_quantized<2, &IReader::r_float_q16>},
    {"r_float_q8", read_quantized<1, &IReader::r_float_q8>},
    {"r_angle16", read_number<2, &IReader::r_angle16>},
    {"r_angle8", read_number<1, &IReader::r_angle8>},
    {"r_dir", read_vector<2, &IReader::r_dir>},
    {"r_sdir", read_vector<6, &IReader::r_sdir>},
    {"r_stringZ", read_string}, {"r_elapsed", read_elapsed},
    {"r_advance", read_advance}, {"r_eof", read_eof},
    {nullptr, nullptr}
};

// Exercises the actual LuaBind userdata and pcall boundary on the device,
// not just the arithmetic helper. No savegame files are touched.
void reader_smoke_test(lua_State* L)
{
    const int top = lua_gettop(L);
    unsigned char bytes[] = {7, 'o', 'k', 0, 'x'};
    IReader probe(bytes, sizeof(bytes));
    const char* script = R"lua(
        local r = ...
        assert(r:r_u8() == 7 and r:r_stringZ() == 'ok')
        assert(r:r_tell() == 4 and r:r_elapsed() == 1)
        assert(not pcall(function() r:r_u32() end))
        assert(not pcall(function() r:r_stringZ() end))
        assert(not pcall(function() r:r_advance(-1) end))
        assert(not pcall(function() r:r_seek(6) end))
        assert(r:r_tell() == 4 and r:r_u8() == 120 and r:r_eof())
        r:r_seek(0)
        assert(r:r_u16() == 0x6f07)
    )lua";
    Msg("* Lua reader runtime self-test (expected bounds diagnostics below)");
    int status = luaL_loadstring(L, script);
    if (status == 0)
    {
        luabind::detail::pointer_converter::to_lua(L, &probe);
        status = lua_pcall(L, 1, 0, 0);
    }
    if (status)
    {
        const char* message = lua_tostring(L, -1);
        Msg("! Lua reader runtime self-test failed: %s", message ? message : "unknown Lua error");
    }
    else
        Msg("* Lua reader runtime self-test passed");
    lua_settop(L, top);
}
} // namespace

void CScriptReader::script_register(lua_State* luaState)
{
    using namespace luabind;
    module(luaState)[class_<IReader>("reader")];
    auto* cls = detail::class_registry::get_registry(luaState)->find_class(typeid(IReader));
    // Both tables are used by luabind (instance lookup and reader.r_*).
    cls->get_table(luaState);
    luaL_register(luaState, nullptr, reader_methods);
    lua_pop(luaState, 1);
    cls->get_default_table(luaState);
    luaL_register(luaState, nullptr, reader_methods);
    lua_pop(luaState, 1);
    reader_smoke_test(luaState);
}
