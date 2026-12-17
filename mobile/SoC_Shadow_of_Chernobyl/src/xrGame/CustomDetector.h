#pragma once
#include "inventory_item_object.h"
#include "xrEngine/Feel_Touch.h"
#include "HudSound.h"
#include "CustomZone.h"
#include "Artefact.h"
#include "ai_sounds.h"

class CCustomZone;
class CInventoryOwner;
class CZoneList;

struct ITEM_TYPE
{
    Fvector2 freq; // min,max
    bool freq_hz = false; // ТЧ: freq -- частота сигнала (Гц) у края и у центра зоны, а не период
    HUD_SOUND_ITEM detect_snds;

    shared_str zone_map_location;
    shared_str nightvision_particle;
};

//описание зоны, обнаруженной детектором
struct ITEM_INFO
{
    ITEM_TYPE* curr_ref;
    float snd_time;
    //текущая частота работы датчика
    float cur_period;
    // particle for night-vision mode
    CParticlesObject* pParticle;

    ITEM_INFO();
    ~ITEM_INFO();
};

template <typename K>
class CDetectList : public Feel::Touch
{
protected:
    typedef xr_map<shared_str, ITEM_TYPE> TypesMap;
    typedef typename TypesMap::iterator TypesMapIt;
    TypesMap m_TypesMap;

public:
    typedef xr_map<K*, ITEM_INFO> ItemsMap;
    typedef typename ItemsMap::iterator ItemsMapIt;
    ItemsMap m_ItemInfos;

protected:
    virtual void feel_touch_new(IGameObject* O)
    {
        K* pK = smart_cast<K*>(O);
        R_ASSERT(pK);
        TypesMapIt it = m_TypesMap.find(O->cNameSect());
        R_ASSERT(it != m_TypesMap.end());
        m_ItemInfos[pK].snd_time = 0.0f;
        m_ItemInfos[pK].curr_ref = &(it->second);
    }
    virtual void feel_touch_delete(IGameObject* O)
    {
        K* pK = smart_cast<K*>(O);
        R_ASSERT(pK);
        m_ItemInfos.erase(pK);
    }

public:
    void destroy()
    {
        TypesMapIt it = m_TypesMap.begin();
        for (; it != m_TypesMap.end(); ++it)
            HUD_SOUND_ITEM::DestroySound(it->second.detect_snds);
    }
    void clear()
    {
        m_ItemInfos.clear();
        Feel::Touch::feel_touch.clear();
    }
    virtual void load(LPCSTR sect, LPCSTR prefix)
    {
        u32 i = 1;
        string256 temp;
        do
        {
            xr_sprintf(temp, "%s_class_%d", prefix, i);
            if (pSettings->line_exist(sect, temp))
            {
                shared_str item_sect = pSettings->r_string(sect, temp);

                m_TypesMap.insert(std::make_pair(item_sect, ITEM_TYPE()));
                ITEM_TYPE& item_type = m_TypesMap[item_sect];

                xr_sprintf(temp, "%s_freq_%d", prefix, i);
                if (pSettings->line_exist(sect, temp))
                    item_type.freq = pSettings->r_fvector2(sect, temp);
                else
                {
                    // Тень Чернобыля: zone_min_freq_N / zone_max_freq_N -- частота сигнала в герцах.
                    string256 t2;
                    xr_sprintf(t2, "%s_min_freq_%d", prefix, i);
                    const float mn = pSettings->read_if_exists<float>(sect, t2, 0.1f);
                    xr_sprintf(t2, "%s_max_freq_%d", prefix, i);
                    const float mx = pSettings->read_if_exists<float>(sect, t2, 20.f);
                    item_type.freq.set(mn, mx);
                    item_type.freq_hz = true;
                }

                xr_sprintf(temp, "%s_map_location_%d", prefix, i);
                if (pSettings->line_exist(sect, temp))
                    item_type.zone_map_location = pSettings->r_string(sect, temp);

                xr_sprintf(temp, "%s_sound_%d_", prefix, i);
                HUD_SOUND_ITEM::LoadSound(sect, temp, item_type.detect_snds, SOUND_TYPE_ITEM);

                ++i;
            }
            else
                break;

        } while (true);
    }
};

class CAfList : public CDetectList<CArtefact>
{
protected:
    virtual bool feel_touch_contact(IGameObject* O);

public:
    CAfList() : m_af_rank(0) {}
    int m_af_rank;
};

class CUIArtefactDetectorBase;

class CCustomDetector : public CHudItemObject
{
    typedef CHudItemObject inherited;

protected:
    CUIArtefactDetectorBase* m_ui;
    bool m_bFastAnimMode;
    bool m_bNeedActivation;

public:
    CCustomDetector();
    virtual ~CCustomDetector();

    virtual bool net_Spawn(CSE_Abstract* DC);
    virtual void Load(LPCSTR section);

    virtual void OnH_A_Chield();
    virtual void OnH_B_Independent(bool just_before_destroy);

    virtual void shedule_Update(u32 dt);
    virtual void UpdateCL();

    bool IsWorking();

    virtual void OnMoveToSlot(const SInvItemPlace& prev);
    virtual void OnMoveToRuck(const SInvItemPlace& prev);

    virtual void OnActiveItem();
    virtual void OnHiddenItem();
    virtual void OnStateSwitch(u32 S, u32 oldState);
    virtual void OnAnimationEnd(u32 state);
    virtual void UpdateXForm();

    void ToggleDetector(bool bFastMode);
    void HideDetector(bool bFastMode);
    void ShowDetector(bool bFastMode);
    float m_fAfDetectRadius;
    virtual bool CheckCompatibility(CHudItem* itm);

    virtual u32 ef_detector_type() const { return 1; };
protected:
    bool CheckCompatibilityInt(CHudItem* itm, u16* slot_to_activate);
    void TurnDetectorInternal(bool b);
    void UpdateNightVisionMode(bool b_off);
    void UpdateVisibility();
    virtual void UpfateWork();
    virtual void UpdateAf(){};
    virtual void CreateUI(){};

    bool m_bWorking;
    float m_fAfVisRadius;
#if defined(XR_PLATFORM_ANDROID)
    // Тень Чернобыля: детекторы сигналят у аномалий и радиации (zone_class_N в секции предмета); артефакты по
    // af_class_N, как в ЗП, там не описаны.
    CZoneList* m_soc_zones{};
    float m_fSocZoneRadius{ 10.f };
    float m_fSocTouchTime{ 1.f };
    // Детектор ТЧ без своего худа в руку не берётся: он работает сам из слота (SocPassiveUpdate зовёт игрок).
    bool m_bSocPassive{};
    void UpdateSocZones();
    virtual void OnSocZoneBeep(float /*rel_dist*/) {}

public:
    void SocPassiveUpdate();
    void net_Relcase(IGameObject* O) override;

protected:
#endif
    float m_fDecayRate; //Alundaio
    CAfList m_artefacts;
};

class CZoneList : public CDetectList<CCustomZone>
{
protected:
    virtual bool feel_touch_contact(IGameObject* O);

#if defined(XR_PLATFORM_ANDROID)
    // Clear Sky: в списке детектора (all_zone_detector) только радиация и гравитация -- щелчки у огненных, химических,
    // электрических и пси-аномалий не звучали (бетатестер, 25.10). Остальные берут звук и частоту первого класса списка.
    shared_str m_template_section;
    shared_str m_template_prefix;
    // Номера классов из списка (zone_class_N), чтобы подбирать звук зонам по префиксу имени секции (14.11).
    xr_map<shared_str, int> m_class_index;
    bool add_type(LPCSTR new_sect, int idx);
    bool match_by_prefix(IGameObject* O);

public:
    // Список худа (счётчик радиации) щёлкает только у зон своего списка, как в оригинале; расширение на огонь, химию, пси и
    // электричество -- только у детектора аномалий (бетатестеры, 25.10: «фонили» деревья и костры).
    bool m_hud_list = false;

protected:
#endif

public:
    CZoneList();
    virtual ~CZoneList();
#if defined(XR_PLATFORM_ANDROID)
    virtual void load(LPCSTR sect, LPCSTR prefix);
#endif
}; // class CZoneList
