#include "stdafx.h"
#include "CustomHUD.h"

// HUD_CROSSHAIR (опция «Показывать прицел») по умолчанию включён, как в оригинале: у нового профиля игрок иначе остаётся
// без прицела и не знает, где его включать. Сохранённое в user.ltx значение по-прежнему главнее.
Flags32 psHUD_Flags = {HUD_CROSSHAIR | HUD_CROSSHAIR_RT | HUD_WEAPON_RT | HUD_WEAPON_RT2 | HUD_CROSSHAIR_DYNAMIC | HUD_CROSSHAIR_RT2 |
    HUD_DRAW_RT | HUD_DRAW_RT2};
