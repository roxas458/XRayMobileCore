#include "StdAfx.h"
#include "CustomDetector.h"
#include "ui/ArtefactDetectorUI.h"
#include "HUDManager.h"
#include "Inventory.h"
#include "Level.h"
#include "map_manager.h"
#include "ActorEffector.h"
#include "Actor.h"
#include "xrUICore/Windows/UIWindow.h"
#include "player_hud.h"
#include "Weapon.h"

ITEM_INFO::ITEM_INFO() : snd_time(0), cur_period(0)
{
    pParticle = nullptr;
    curr_ref = nullptr;
}

ITEM_INFO::~ITEM_INFO()
{
    if (pParticle)
        CParticlesObject::Destroy(pParticle);
}

bool CCustomDetector::CheckCompatibilityInt(CHudItem* itm, u16* slot_to_activate)
{
    if (itm == nullptr)
        return true;

    CInventoryItem& iitm = itm->item();
    u32 slot = iitm.BaseSlot();
    bool bres = (slot == INV_SLOT_2 || slot == KNIFE_SLOT || slot == BOLT_SLOT);
    if (!bres && slot_to_activate)
    {
        *slot_to_activate = NO_ACTIVE_SLOT;
        if (m_pInventory->ItemFromSlot(BOLT_SLOT))
            *slot_to_activate = BOLT_SLOT;

        if (m_pInventory->ItemFromSlot(KNIFE_SLOT))
            *slot_to_activate = KNIFE_SLOT;

        if (m_pInventory->ItemFromSlot(INV_SLOT_3) && m_pInventory->ItemFromSlot(INV_SLOT_3)->BaseSlot() != INV_SLOT_3)
            *slot_to_activate = INV_SLOT_3;

        if (m_pInventory->ItemFromSlot(INV_SLOT_2) && m_pInventory->ItemFromSlot(INV_SLOT_2)->BaseSlot() != INV_SLOT_3)
            *slot_to_activate = INV_SLOT_2;

        if (*slot_to_activate != NO_ACTIVE_SLOT)
            bres = true;
    }

    if (itm->GetState() != CHUDState::eShowing)
        bres = bres && !itm->IsPending();

    if (bres)
    {
        CWeapon* W = smart_cast<CWeapon*>(itm);
        if (W)
            bres = bres && (W->GetState() != CHUDState::eBore) && (W->GetState() != CWeapon::eReload) &&
                (W->GetState() != CWeapon::eSwitch) && !W->IsZoomed();
    }
    return bres;
}

bool CCustomDetector::CheckCompatibility(CHudItem* itm)
{
    if (!inherited::CheckCompatibility(itm))
        return false;

    if (!CheckCompatibilityInt(itm, NULL))
    {
        HideDetector(true);
        return false;
    }
    return true;
}

void CCustomDetector::HideDetector(bool bFastMode)
{
    if (GetState() == eIdle)
        ToggleDetector(bFastMode);
}

void CCustomDetector::ShowDetector(bool bFastMode)
{
    if (GetState() == eHidden)
        ToggleDetector(bFastMode);
}

void CCustomDetector::ToggleDetector(bool bFastMode)
{
#if defined(XR_PLATFORM_ANDROID)
    if (m_bSocPassive)
    {
        m_bNeedActivation = false;
        return;
    }
#endif
    m_bNeedActivation = false;
    m_bFastAnimMode = bFastMode;

    if (GetState() == eHidden)
    {
        PIItem iitem = m_pInventory->ActiveItem();
        CHudItem* itm = (iitem) ? iitem->cast_hud_item() : NULL;
        u16 slot_to_activate = NO_ACTIVE_SLOT;

        if (CheckCompatibilityInt(itm, &slot_to_activate))
        {
            if (slot_to_activate != NO_ACTIVE_SLOT)
            {
                m_pInventory->Activate(slot_to_activate);
                m_bNeedActivation = true;
            }
            else
            {
                SwitchState(eShowing);
                TurnDetectorInternal(true);
            }
        }
    }
    else if (GetState() == eIdle)
        SwitchState(eHiding);
}

void CCustomDetector::OnStateSwitch(u32 S, u32 oldState)
{
    inherited::OnStateSwitch(S, oldState);

    switch (S)
    {
    case eShowing:
    {
        g_player_hud->attach_item(this);
        m_sounds.PlaySound("sndShow", Fvector().set(0, 0, 0), this, true, false);
        PlayHUDMotion(m_bFastAnimMode ? "anm_show_fast" : "anm_show", "anim_show", FALSE /*TRUE*/, this, GetState());
        SetPending(TRUE);
    }
    break;
    case eHiding:
    {
        if (oldState != eHiding)
        {
            m_sounds.PlaySound("sndHide", Fvector().set(0, 0, 0), this, true, false);
            PlayHUDMotion(m_bFastAnimMode ? "anm_hide_fast" : "anm_hide", "anim_show", FALSE/*TRUE*/, this, GetState());
            SetPending(TRUE);
        }
    }
    break;
    case eIdle:
    {
        PlayAnimIdle();
        SetPending(FALSE);
    }
    break;
    }
}

void CCustomDetector::OnAnimationEnd(u32 state)
{
    inherited::OnAnimationEnd(state);
    switch (state)
    {
    case eShowing:
    {
        SwitchState(eIdle);
        if (IsUsingCondition() && m_fDecayRate > 0.f)
            this->SetCondition(-m_fDecayRate);
    }
    break;
    case eHiding:
    {
        SwitchState(eHidden);
        TurnDetectorInternal(false);
        g_player_hud->detach_item(this);
    }
    break;
    }
}

void CCustomDetector::UpdateXForm() { CInventoryItem::UpdateXForm(); }
void CCustomDetector::OnActiveItem() { return; }
void CCustomDetector::OnHiddenItem() {}
CCustomDetector::CCustomDetector()
{
    m_ui = NULL;
    m_bFastAnimMode = false;
    m_bNeedActivation = false;
}

CCustomDetector::~CCustomDetector()
{
    m_artefacts.destroy();
#if defined(XR_PLATFORM_ANDROID)
    if (m_soc_zones)
    {
        m_soc_zones->clear();
        m_soc_zones->destroy();
        xr_delete(m_soc_zones);
    }
#endif
    TurnDetectorInternal(false);
    xr_delete(m_ui);
}

bool CCustomDetector::net_Spawn(CSE_Abstract* DC)
{
    TurnDetectorInternal(false);
    return (inherited::net_Spawn(DC));
}

void CCustomDetector::Load(LPCSTR section)
{
    m_animation_slot = 7;
    inherited::Load(section);

    m_fAfDetectRadius = pSettings->read_if_exists<float>(section, "af_radius", 30.0f);
    m_fAfVisRadius = pSettings->read_if_exists<float>(section, "af_vis_radius", 2.0f);
    m_fDecayRate = READ_IF_EXISTS(pSettings, r_float, section, "decay_rate", 0.f); //Alundaio
    m_artefacts.load(section, "af");
#if defined(XR_PLATFORM_ANDROID)
    if (ShadowOfChernobylMode && pSettings->line_exist(section, "zone_class_1"))
    {
        if (!m_soc_zones)
            m_soc_zones = xr_new<CZoneList>();
        m_soc_zones->load(section, "zone");
        m_fSocZoneRadius = pSettings->read_if_exists<float>(section, "radius", 10.f);
        m_bSocPassive = !pSettings->line_exist(section, "hud");
    }
#endif

    m_sounds.LoadSound(section, "snd_draw", "sndShow");
    m_sounds.LoadSound(section, "snd_holster", "sndHide");
}

void CCustomDetector::shedule_Update(u32 dt)
{
    inherited::shedule_Update(dt);

    if (!IsWorking())
        return;

    Position().set(H_Parent()->Position());

    Fvector P;
    P.set(H_Parent()->Position());

    if (IsUsingCondition() && GetCondition() <= 0.01f)
        return;

    m_artefacts.feel_touch_update(P, m_fAfDetectRadius);
#if defined(XR_PLATFORM_ANDROID)
    if (m_soc_zones && !m_bSocPassive)
        m_soc_zones->feel_touch_update(P, m_fSocZoneRadius);
#endif
}

bool CCustomDetector::IsWorking() { return m_bWorking && H_Parent() && H_Parent() == Level().CurrentViewEntity(); }
void CCustomDetector::UpfateWork()
{
    UpdateAf();
#if defined(XR_PLATFORM_ANDROID)
    if (m_soc_zones && !m_bSocPassive)
        UpdateSocZones();
#endif
    m_ui->update();
}

#if defined(XR_PLATFORM_ANDROID)
// Как в оригинале ТЧ: детектор в слоте щёлкает и пищит сам, в руки его не берут (игроки, 5.12: «детектор на аномалии не
// реагирует, счётчик Гейгера когда как» -- работал только вынутый кнопкой).
void CCustomDetector::SocPassiveUpdate()
{
    if (!m_soc_zones || !m_bSocPassive || !H_Parent())
        return;
    if (IsUsingCondition() && GetCondition() <= 0.01f)
        return;
    m_fSocTouchTime += Device.fTimeDelta;
    if (m_fSocTouchTime >= 0.2f)
    {
        m_fSocTouchTime = 0.f;
        Position().set(H_Parent()->Position());
        Fvector P;
        P.set(H_Parent()->Position());
        m_soc_zones->feel_touch_update(P, m_fSocZoneRadius);
    }
    UpdateSocZones();
}

void CCustomDetector::net_Relcase(IGameObject* O)
{
    inherited::net_Relcase(O);
    if (m_soc_zones)
        m_soc_zones->feel_touch_relcase(O);
}

// Сигнал у зон, как у детектора ТЧ: у каждого класса зоны -- ближайшая, частота растёт от zone_min_freq у края
// радиуса до zone_max_freq у самой зоны, звук -- из zone_sound_N_ (счётчик Гейгера у радиации).
void CCustomDetector::UpdateSocZones()
{
    auto& infos = m_soc_zones->m_ItemInfos;
    if (infos.empty() || !H_Parent())
        return;
    if (IsUsingCondition() && GetCondition() <= 0.01f)
        return;

    const Fvector pos = H_Parent()->Position();
    xr_map<ITEM_TYPE*, std::pair<CCustomZone*, float>> nearest;
    for (auto& [zone, info] : infos)
    {
        if (!info.curr_ref || !zone->IsEnabled())
            continue;
        const float d = _max(0.f, pos.distance_to(zone->Position()) - zone->Radius());
        auto it = nearest.find(info.curr_ref);
        if (it == nearest.end() || d < it->second.second)
            nearest[info.curr_ref] = { zone, d };
    }

    for (auto& [type, nz] : nearest)
    {
        ITEM_INFO& info = infos[nz.first];
        float rel = nz.second / m_fSocZoneRadius;
        clamp(rel, 0.f, 1.f);

        float period;
        if (type->freq_hz)
        {
            const float k = 1.f - rel;
            const float hz = type->freq.x + (type->freq.y - type->freq.x) * (k * k);
            period = 1.f / _max(hz, 0.05f);
        }
        else
            period = type->freq.x + (type->freq.y - type->freq.x) * (rel * rel);
        info.cur_period = period;

        if (info.snd_time > info.cur_period)
        {
            info.snd_time = 0;
            HUD_SOUND_ITEM::PlaySound(type->detect_snds, Fvector().set(0, 0, 0), this, true, false);
            if (type->detect_snds.m_activeSnd)
                type->detect_snds.m_activeSnd->snd.set_frequency(0.9f + 0.5f * (1.f - rel));
            {
                static u32 s_logged = 0;
                static CCustomZone* s_last = nullptr;
                if (s_logged < 30 && s_last != nz.first)
                {
                    s_last = nz.first;
                    ++s_logged;
                    Msg("* Детектор ТЧ: сигнал у %s (%.1f м)", nz.first->cName().c_str(), nz.second);
                }
            }
            OnSocZoneBeep(rel);
        }
        else
            info.snd_time += Device.fTimeDelta;
    }
}
#endif

void CCustomDetector::UpdateVisibility()
{
    // check visibility
    attachable_hud_item* i0 = g_player_hud->attached_item(0);
    if (i0 && HudItemData())
    {
        bool bClimb = ((Actor()->MovingState() & mcClimb) != 0);
        if (bClimb)
        {
            HideDetector(true);
            m_bNeedActivation = true;
        }
        else
        {
            CWeapon* wpn = smart_cast<CWeapon*>(i0->m_parent_hud_item);
            if (wpn)
            {
                u32 state = wpn->GetState();
                if (wpn->IsZoomed() || state == CWeapon::eReload || state == CWeapon::eSwitch)
                {
                    HideDetector(true);
                    m_bNeedActivation = true;
                }
            }
        }
    }
    else if (m_bNeedActivation)
    {
        attachable_hud_item* i0 = g_player_hud->attached_item(0);
        bool bClimb = ((Actor()->MovingState() & mcClimb) != 0);
        if (!bClimb)
        {
            CHudItem* huditem = (i0) ? i0->m_parent_hud_item : NULL;
            bool bChecked = !huditem || CheckCompatibilityInt(huditem, 0);

            if (bChecked)
                ShowDetector(true);
        }
    }
}

void CCustomDetector::UpdateCL()
{
    inherited::UpdateCL();

    if (H_Parent() != Level().CurrentEntity())
        return;

    UpdateVisibility();
    if (!IsWorking())
        return;
    UpfateWork();
}

void CCustomDetector::OnH_A_Chield() { inherited::OnH_A_Chield(); }
void CCustomDetector::OnH_B_Independent(bool just_before_destroy)
{
    inherited::OnH_B_Independent(just_before_destroy);

    m_artefacts.clear();
#if defined(XR_PLATFORM_ANDROID)
    if (m_soc_zones)
        m_soc_zones->clear();
#endif

	if (GetState() != eHidden)
	{
		// Detaching hud item and animation stop in OnH_A_Independent
		TurnDetectorInternal(false);
		SwitchState(eHidden);
	}
}

void CCustomDetector::OnMoveToRuck(const SInvItemPlace& prev)
{
    inherited::OnMoveToRuck(prev);
    if (prev.type == eItemPlaceSlot)
    {
        SwitchState(eHidden);
        g_player_hud->detach_item(this);
    }
    TurnDetectorInternal(false);
    StopCurrentAnimWithoutCallback();
}

void CCustomDetector::OnMoveToSlot(const SInvItemPlace& prev) { inherited::OnMoveToSlot(prev); }
void CCustomDetector::TurnDetectorInternal(bool b)
{
    m_bWorking = b;
    if (b && m_ui == NULL)
    {
        CreateUI();
    }
    else
    {
        //.		xr_delete			(m_ui);
    }

    UpdateNightVisionMode(b);
}

#include "game_base_space.h"
void CCustomDetector::UpdateNightVisionMode(bool b_on) {}
bool CAfList::feel_touch_contact(IGameObject* O)
{
    TypesMapIt it = m_TypesMap.find(O->cNameSect());

    bool res = (it != m_TypesMap.end());
    if (res)
    {
        CArtefact* pAf = smart_cast<CArtefact*>(O);

        if (pAf->GetAfRank() > m_af_rank)
            res = false;
    }
    return res;
}
