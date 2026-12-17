#pragma once
#include "CustomDetector.h"

class CUIArtefactDetectorSimple;

class CSimpleDetector : public CCustomDetector
{
    typedef CCustomDetector inherited;

public:
    CSimpleDetector();
    virtual ~CSimpleDetector();

protected:
    //.	virtual void 	UpdateZones					();
    virtual void UpdateAf();
#if defined(XR_PLATFORM_ANDROID)
    void OnSocZoneBeep(float rel_dist) override;
#endif
    virtual void CreateUI();
    CUIArtefactDetectorSimple& ui();
};
