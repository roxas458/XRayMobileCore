#include "pch_script.h"
#include "AcidFog.h"

CAcidFog::CAcidFog() {}
CAcidFog::~CAcidFog() {}

void CAcidFog::script_register(lua_State* luaState)
{
    using namespace luabind;

    module(luaState)
    [
        class_<CAcidFog, CMosquitoBald>("CAcidFog")
            .def(constructor<>())
    ];
}
