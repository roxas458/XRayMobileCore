#pragma once

#include "MosquitoBald.h"

// Oblivion Lost Remake: "zone_fog_s" anomaly. Behaves like the mosquito bald zone (periodic
// hit while inside) until the mod's own effects are ported.
class CAcidFog : public CMosquitoBald
{
private:
    typedef CMosquitoBald inherited;

public:
    CAcidFog();
    virtual ~CAcidFog();

private:
    DECLARE_SCRIPT_REGISTER_FUNCTION(CMosquitoBald);
};
