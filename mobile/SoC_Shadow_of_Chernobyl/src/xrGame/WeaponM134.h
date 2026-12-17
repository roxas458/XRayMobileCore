#pragma once

#include "WeaponMagazined.h"

// Oblivion Lost Remake: minigun. The mod's engine has a dedicated class; here it is a plain
// magazine weapon until the spin-up behaviour is ported.
class CWeaponM134 : public CWeaponMagazined
{
private:
    typedef CWeaponMagazined inherited;

public:
    CWeaponM134();
    virtual ~CWeaponM134();

private:
    DECLARE_SCRIPT_REGISTER_FUNCTION(CWeaponMagazined);
};
