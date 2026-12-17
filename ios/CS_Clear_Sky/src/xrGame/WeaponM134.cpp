#include "pch_script.h"
#include "WeaponM134.h"

CWeaponM134::CWeaponM134() : CWeaponMagazined(SOUND_TYPE_WEAPON_SUBMACHINEGUN) {}
CWeaponM134::~CWeaponM134() {}

void CWeaponM134::script_register(lua_State* luaState)
{
    using namespace luabind;

    module(luaState)
    [
        class_<CWeaponM134, CWeaponMagazined>("CWeaponM134")
            .def(constructor<>())
    ];
}
