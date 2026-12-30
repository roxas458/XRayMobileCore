////////////////////////////////////////////////////////////////////////////
//	Module 		: script_reader_script.cpp
//	Created 	: 05.10.2004
//  Modified 	: 05.10.2004
//	Author		: Dmitriy Iassenev
//	Description : Script reader
////////////////////////////////////////////////////////////////////////////

#include "pch_script.h"
#include <stdexcept>
#include <cstring>

#include "base_client_classes_wrappers.h"

// Чтение за концом данных из скрипта (сохранение не совпало по формату со скриптами: счётчик из чужих байт даёт цикл на
// миллионы шагов, 16.11) -- ошибка скрипта вместо порчи памяти/зависания. luabind превращает исключение в ошибку Lua.
static inline void reader_need(IReader* self, size_t n)
{
    if (self->elapsed() < 0 || n > size_t(self->elapsed()))
    {
        Msg("! Lua reader bounds: offset=%llu length=%llu requested=%llu", (unsigned long long)self->tell(), (unsigned long long)self->length(), (unsigned long long)n);
        throw std::runtime_error("reader: read beyond end of data");
    }
}

void CScriptReader::script_register(lua_State* luaState)
{
    using namespace luabind;

    module(luaState)
    [
        class_<IReader>("reader")
            .def("r_seek", +[](IReader* self, size_t pos) {
                if (pos > self->length()) throw std::runtime_error("reader: invalid seek");
                self->seek(pos);
            })
            .def("r_tell", &IReader::tell)
            .def("r_vec3", +[](IReader* self, Fvector* arg0) { reader_need(self, 12); self->r_fvector3(*arg0); })
            .def("r_bool", +[](IReader* self) { reader_need(self, 1); return !!self->r_u8(); })
            .def("r_float", +[](IReader* self) { reader_need(self, 4); return self->r_float(); })
            .def("r_u64", +[](IReader* self) { reader_need(self, 8); return self->r_u64(); })
            .def("r_s64", +[](IReader* self) { reader_need(self, 8); return self->r_s64(); })
            .def("r_u32", +[](IReader* self) { reader_need(self, 4); return self->r_u32(); })
            .def("r_s32", +[](IReader* self) { reader_need(self, 4); return self->r_s32(); })
            .def("r_u16", +[](IReader* self) { reader_need(self, 2); return self->r_u16(); })
            .def("r_s16", +[](IReader* self) { reader_need(self, 2); return self->r_s16(); })
            .def("r_u8", +[](IReader* self) { reader_need(self, 1); return self->r_u8(); })
            .def("r_s8", +[](IReader* self) { reader_need(self, 1); return self->r_s8(); })
            .def("r_float_q16", +[](IReader* self, float min, float max) { reader_need(self, 2); return self->r_float_q16(min, max); })
            .def("r_float_q8", +[](IReader* self, float min, float max) { reader_need(self, 1); return self->r_float_q8(min, max); })
            .def("r_angle16", +[](IReader* self) { reader_need(self, 2); return self->r_angle16(); })
            .def("r_angle8", +[](IReader* self) { reader_need(self, 1); return self->r_angle8(); })
            .def("r_dir", +[](IReader* self, Fvector& v) { reader_need(self, 2); self->r_dir(v); })
            .def("r_sdir", +[](IReader* self, Fvector& v) { reader_need(self, 6); self->r_sdir(v); })
            .def("r_stringZ", +[](IReader* self)
            {
                reader_need(self, 1);
                if (!std::memchr(self->pointer(), 0, size_t(self->elapsed())))
                    throw std::runtime_error("reader: unterminated string");
                shared_str temp; // XXX: will the string be saved in shared memory?
                self->r_stringZ(temp);
                return temp.c_str();
            })
            .def("r_elapsed", &IReader::elapsed)
            .def("r_advance", +[](IReader* self, size_t count) {
                reader_need(self, count);
                self->advance(count);
            })
            .def("r_eof", &IReader::eof)
    ];
}
