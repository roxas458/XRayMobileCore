#include "StdAfx.h"
#include "UIPdaWnd.h"
#include "PDA.h"

#include "xrUICore/XML/xrUIXmlParser.h"
#include "UIXmlInit.h"
#include "UIInventoryUtilities.h"

#include "Level.h"
#include "UIGameCustom.h"

#include "xrUICore/Static/UIStatic.h"
#include "xrUICore/Windows/UIFrameWindow.h"
#include "xrUICore/TabControl/UITabControl.h"
#include "UIMapWnd.h"
#include "xrUICore/Windows/UIFrameLineWnd.h"
#include "Common/object_broker.h"
#include "UIMessagesWindow.h"
#include "UIMainIngameWnd.h"
#include "xrUICore/TabControl/UITabButton.h"
#include "xrUICore/Static/UIAnimatedStatic.h"

#include "UIHelper.h"
#include "xrUICore/Hint/UIHint.h"
#include "xrUICore/Buttons/UIBtnHint.h"
#include "UITaskWnd.h"
#include "UIFactionWarWnd.h"
#include "UIActorInfo.h"
#include "UIRankingWnd.h"
#include "UILogsWnd.h"
#include "UIScriptWnd.h"
#include "soc/UISocPdaAux.h"
#include "xrUICore/Cursor/UICursor.h"
#include "soc/UISocEventsWnd.h"
#include "soc/UISocDiaryWnd.h"
#include "soc/UISocPdaContactsWnd.h"
#include "soc/UISocStalkersRankingWnd.h"
#include "soc/UISocEncyclopediaWnd.h"
#include "UIMainIngameWnd.h"

#define PDA_XML "pda.xml"

u32 g_pda_info_state = 0;

void RearrangeTabButtons(CUITabControl* pTab);
void RearrangeTabButtons(CUITabControl* pTab, xr_vector<Fvector2>& vec_sign_places);
CDialogHolder* CurrentDialogHolder();

CUIPdaWnd::CUIPdaWnd() : CUIDialogWnd(CUIPdaWnd::GetDebugType())
{
    pUIMapWnd = nullptr;
    pUITaskWnd = nullptr;
    pUIFactionWarWnd = nullptr;
    pUIActorInfo = nullptr;
    pUIRankingWnd = nullptr;
    pUILogsWnd = nullptr;
    m_hint_wnd = nullptr;
    Init();
    if (ShadowOfChernobylMode)
        SetAspect43(true);
}

CUIPdaWnd::~CUIPdaWnd()
{
    if (pUISocEvents)
        delete_data(pUISocEvents);
    if (pUISocDiary)
        delete_data(pUISocDiary);
    if (pUISocContacts)
        delete_data(pUISocContacts);
    if (pUISocRanking)
        delete_data(pUISocRanking);
    if (pUISocEncyclopedia)
        delete_data(pUISocEncyclopedia);
    if (pUIMapWnd)
        delete_data(pUIMapWnd);
    if (pUITaskWnd)
        delete_data(pUITaskWnd);
    if (pUIFactionWarWnd)
        delete_data(pUIFactionWarWnd);
    if (pUIActorInfo)
        delete_data(pUIActorInfo);
    if (pUIRankingWnd)
        delete_data(pUIRankingWnd);
    if (pUILogsWnd)
        delete_data(pUILogsWnd);
    delete_data(m_hint_wnd);
    if (UINoice)
        delete_data(UINoice);
}

void CUIPdaWnd::Init()
{
    CUIXml uiXml;
    uiXml.Load(CONFIG_PATH, UI_PATH, UI_PATH_DEFAULT, PDA_XML);

    m_pActiveDialog = NULL;
    m_sActiveSection = "";

    CUIXmlInit::InitWindow(uiXml, "main", 0, this);

    UIMainPdaFrame = UIHelper::CreateStatic(uiXml, "background_static", this);

    CUIXmlInit::InitAutoStaticGroup(uiXml, "", 0, this);

    m_caption = UIHelper::CreateStatic(uiXml, "caption_static", this, false);
    m_caption_const = m_caption ? m_caption->GetText() : "";

    // Main buttons background
    CUIWindow* buttons_background = this;
    if (UIHelper::CreateFrameLine(uiXml, "mbbackground_frame_line", UIMainPdaFrame, false))
        buttons_background = UIMainPdaFrame; // SOC

    // Timer background
    m_clock = UIHelper::CreateStatic(uiXml, "clock_wnd", this, false);
    if (!m_clock)
    {
        const auto timer = UIHelper::CreateFrameLine(uiXml, "timer_frame_line", UIMainPdaFrame, false);
        if (timer && timer->GetTitleText())
            m_clock = timer->GetTitleText(); // SOC
    }

    if (uiXml.NavigateToNode("anim_static")) // XXX: Replace with UIHelper
    {
        auto* anim_static = xr_new<CUIAnimatedStatic>();
        AttachChild(anim_static);
        anim_static->SetAutoDelete(true);
        CUIXmlInit::InitAnimatedStatic(uiXml, "anim_static", 0, anim_static);
    }

    m_btn_close = UIHelper::Create3tButton(uiXml, "close_button", this, false);
    if (m_btn_close)
    {
        m_btn_close->SetAccelerator(kUI_BACK, false, 2);
#if defined(XR_PLATFORM_ANDROID)
        // Крестик закрытия нарисован под указатель мыши: попасть в него
        // пальцем удавалось не с первого раза. Зона втрое шире рисунка --
        // по его собственному размеру с каждой стороны. Полутора раз, с
        // которых начали, на деле не хватило: кнопка размером с ноготь мизинца
        // на экране в две с половиной тысячи точек шириной остаётся мишенью
        // для указателя, а не для пальца.
        m_btn_close->SetTouchPadding(1.0f * m_btn_close->GetHeight());
#endif
        UI().Focus().UnregisterFocusable(m_btn_close);
    }

    m_hint_wnd = UIHelper::CreateHint(uiXml, "hint_wnd", false);

    if (IsGameTypeSingle())
    {
        pUIMapWnd = xr_new<CUIMapWnd>(m_hint_wnd);
        if (!pUIMapWnd->Init("pda_map.xml", "map_wnd", false))
            xr_delete(pUIMapWnd);

        if (!ShadowOfChernobylMode)
        {
            pUITaskWnd = xr_new<CUITaskWnd>(m_hint_wnd);
            if (!pUITaskWnd->Init())
                xr_delete(pUITaskWnd);

            pUIFactionWarWnd = xr_new<CUIFactionWarWnd>(m_hint_wnd);
            if (!pUIFactionWarWnd->Init())
                xr_delete(pUIFactionWarWnd);
        }

        pUIActorInfo = xr_new<CUIActorInfoWnd>();
        if (!pUIActorInfo->Init())
            xr_delete(pUIActorInfo);

        if (!ShadowOfChernobylMode)
        {
            pUIRankingWnd = xr_new<CUIRankingWnd>();
            if (!pUIRankingWnd->Init())
                xr_delete(pUIRankingWnd);

            pUILogsWnd = xr_new<CUILogsWnd>();
            if (!pUILogsWnd->Init())
                xr_delete(pUILogsWnd);
        }
        else
        {
            pUISocEvents = xr_new<CUISocEventsWnd>();
            pUISocEvents->Init();

            pUISocContacts = xr_new<CUISocPdaContactsWnd>();
            pUISocContacts->Init();

            pUISocDiary = xr_new<CUISocDiaryWnd>();
            pUISocDiary->Init();

            pUISocEncyclopedia = xr_new<CUISocEncyclopediaWnd>();
            pUISocEncyclopedia->Init();

            pUISocRanking = xr_new<CUISocStalkersRankingWnd>();
            pUISocRanking->Init();
        }
    }

    UITabControl = xr_new<CUITabControl>();
    UITabControl->SetAutoDelete(true);
    buttons_background->AttachChild(UITabControl);
    CUIXmlInit::InitTabControl(uiXml, "tab", 0, UITabControl, true, ShadowOfChernobylMode);
    UITabControl->SetMessageTarget(this);
    UITabControl->SetAcceleratorsMode(true);

    constexpr std::tuple<pcstr, pcstr> known_soc_tab_ids[] =
    {
        {"0", "eptTasks"},
        {"1", "eptMap"},
        {"2", "eptDiary"},
        {"3", "eptContacts"},
        {"4", "eptStalkersRanking"},
        {"5", "eptStatistics"},
        {"6", "eptEncyclopedia"},
    };

    for (u32 i = 0; i < UITabControl->GetTabsCount(); i++)
    {
        CUITabButton* btn = UITabControl->GetButtonByIndex(i);
        if (!btn || !btn->IsIdDefaultAssigned())
            continue;

        for (const auto& [id, replace] : known_soc_tab_ids)
        {
            if (btn->m_btn_id == id)
            {
                btn->m_btn_id = replace;
                break;
            }
        }
    }

    UINoice = xr_new<CUIStatic>("Noise");
    UINoice->SetAutoDelete(true);
    if (!CUIXmlInit::InitStatic(uiXml, "noice_static", 0, UINoice, false))
        xr_delete(UINoice);

    // XXX: dynamically determine if we need to rearrange the tabs
    if (ClearSkyMode)
        RearrangeTabButtons(UITabControl);
    else if (ShadowOfChernobylMode)
    {
        m_soc_updated_sign = xr_new<CUIStatic>("Updated section");
        m_soc_updated_sign->SetAutoDelete(true);
        CUIXmlInit::InitStatic(uiXml, "updated_section_static", 0, m_soc_updated_sign);

        m_soc_old_sign = xr_new<CUIStatic>("Old section");
        m_soc_old_sign->SetAutoDelete(true);
        CUIXmlInit::InitStatic(uiXml, "old_section_static", 0, m_soc_old_sign);

        RearrangeTabButtons(UITabControl, m_soc_sign_places);
    }
}

void CUIPdaWnd::SendMessage(CUIWindow* pWnd, s16 msg, void* pData)
{
    switch (msg)
    {
    case TAB_CHANGED:
    {
        if (pWnd == UITabControl)
        {
            const auto& id = UITabControl->GetActiveId();
            SetActiveSubdialog(id);
        }
        break;
    }
    case BUTTON_CLICKED:
    {
        if (m_btn_close && pWnd == m_btn_close)
        {
            HideDialog();
        }
        break;
    }
    default:
    {
        if (m_pActiveDialog)
            m_pActiveDialog->SendMessage(pWnd, msg, pData);
    }
    };
}

void CUIPdaWnd::Show(bool status)
{
    inherited::Show(status);
#if defined(XR_PLATFORM_ANDROID)
    // Сенсорный слой должен знать, что открыт именно КПК: угол с миникартой
    // служит на планшете клавишей КПК, и пока он открыт, эта клавиша его же
    // и закрывала -- вместе с кнопками, которые в том углу нарисованы.
    if (pInput)
        pInput->TouchSetPdaOpen(status);
#endif
    if (status)
    {
        InventoryUtilities::SendInfoToActor("ui_pda");

        if (!m_sActiveSection.empty())
            SetActiveSubdialog(m_sActiveSection);
        else
        {
            cpcstr subdialog = (pUIMapWnd && !pUITaskWnd) ? "eptMap" : "eptTasks";
            SetActiveSubdialog(subdialog);
            UITabControl->SetActiveTab(subdialog);
        }
    }
    else
    {
        InventoryUtilities::SendInfoToActor("ui_pda_hide");
        CurrentGameUI()->UIMainIngameWnd->SetFlashIconState_(CUIMainIngameWnd::efiPdaTask, false);
        if (m_pActiveDialog)
        {
            m_pActiveDialog->Show(false);
            m_pActiveDialog = pUITaskWnd; //hack for script window
        }
        g_btnHint->Discard();
        g_statHint->Discard();
    }
}

void CUIPdaWnd::Update()
{
    inherited::Update();

    if (m_pActiveDialog)
        m_pActiveDialog->Update();

    if (m_clock)
    {
        auto time = GetGameTimeAsString(InventoryUtilities::etpTimeToMinutes);
        if (m_clock->GetParent() != this) // SOC
        {
            const auto date = GetGameDateAsString(InventoryUtilities::edpDateToDay, '/', true);
            xr_sprintf(time, "%s %s", time.c_str(), date.c_str());
        }
        m_clock->SetText(time.c_str());
    }
    // Порция журнала -- здесь же, в главном потоке: через seqParallel она шла параллельно с Update окна
    // журнала, и оба трогали m_items_ready и m_news_in_queue без замка.
    if (pUILogsWnd)
        pUILogsWnd->PerformWork();
}

void CUIPdaWnd::SetActiveSubdialog(const shared_str& section)
{
    //if (m_sActiveSection == section)
    //    return;

    if (m_pActiveDialog)
    {
        if (UIMainPdaFrame->IsChild(m_pActiveDialog))
            UIMainPdaFrame->DetachChild(m_pActiveDialog);
        UIMainPdaFrame->SetKeyboardCapture(nullptr, true);
        m_pActiveDialog->Show(false);
    }

    const std::tuple<shared_str, pcstr, CUIWindow*> availableWindowsList[] =
    {
        { "eptMap",         nullptr, pUIMapWnd },
        { "eptTasks",       nullptr, pUITaskWnd },
        { "eptFractionWar", nullptr, pUIFactionWarWnd },
        { "eptStatistics",  "ui_pda_actor_info", pUIActorInfo },
        { "eptRanking",     nullptr, pUIRankingWnd },
        { "eptLogs",        nullptr, pUILogsWnd },
        { "eptTasks",             nullptr,                 pUISocEvents },
        { "eptDiary",             "ui_pda_events",         pUISocDiary },
        { "eptContacts",          "ui_pda_contacts",       pUISocContacts },
        { "eptStalkersRanking",   "ui_pda_ranking",        pUISocRanking },
        { "eptEncyclopedia",      "ui_pda_encyclopedia",   pUISocEncyclopedia },
    };

    pcstr soc_infoportion{};
    for (const auto& [id, info, wnd] : availableWindowsList)
    {
        if (section == id && wnd)
        {
            m_pActiveDialog = wnd;
            soc_infoportion = info;
            break;
        }
    }

    if (ShadowOfChernobylMode)
    {
        if (section == "eptMap")
            g_pda_info_state &= ~pda_section::map;
        else if (section == "eptTasks")
            g_pda_info_state &= ~pda_section::quests;
        else if (section == "eptDiary")
            g_pda_info_state &= ~pda_section::diary;
        else if (section == "eptContacts")
            g_pda_info_state &= ~pda_section::contacts;
        else if (section == "eptStalkersRanking")
            g_pda_info_state &= ~pda_section::ranking;
        else if (section == "eptStatistics")
            g_pda_info_state &= ~pda_section::statistics;
        else if (section == "eptEncyclopedia")
            g_pda_info_state &= ~pda_section::encyclopedia;
    }

    luabind::functor<CUIDialogWndEx*> functor;
    if (GEnv.ScriptEngine->functor("pda.set_active_subdialog", functor))
    {
        if (CUIDialogWndEx* scriptWnd = functor(section.c_str()))
        {
            scriptWnd->SetHolder(CurrentDialogHolder());
            m_pActiveDialog = scriptWnd;
        }
    }

    if (m_pActiveDialog)
    {
        if (!ShadowOfChernobylMode)
            InventoryUtilities::SendInfoToActor(section.c_str()); // X-Ray extensions
        if (soc_infoportion)
            InventoryUtilities::SendInfoToActor(soc_infoportion); // SOC

        if (!UIMainPdaFrame->IsChild(m_pActiveDialog))
            UIMainPdaFrame->AttachChild(m_pActiveDialog);
        UIMainPdaFrame->SetKeyboardCapture(m_pActiveDialog, true);
        m_pActiveDialog->Show(true);
        m_sActiveSection = section;
        SetActiveCaption();
    }
    else
    {
        m_sActiveSection = "";
    }
}

void CUIPdaWnd::SetActiveCaption()
{
    if (!m_caption)
        return;

    TABS_VECTOR* btn_vec = UITabControl->GetButtonsVector();
    TABS_VECTOR::iterator it_b = btn_vec->begin();
    TABS_VECTOR::iterator it_e = btn_vec->end();
    for (; it_b != it_e; ++it_b)
    {
        if ((*it_b)->m_btn_id == m_sActiveSection)
        {
            LPCSTR cur = (*it_b)->TextItemControl()->GetText();
            string256 buf;
            strconcat(sizeof(buf), buf, m_caption_const.c_str(), cur);
            SetCaption(buf);
            return;
        }
    }
}

void CUIPdaWnd::Show_SecondTaskWnd(bool status)
{
    if (pUITaskWnd)
    {
        if (status)
        {
            SetActiveSubdialog("eptTasks");
        }
        pUITaskWnd->Show_TaskListWnd(status);
    }
}

void CUIPdaWnd::Show_MapWnd(bool status)
{
    if (pUIMapWnd)
    {
        if (status)
            SetActiveSubdialog("eptMap");
    }
}

void CUIPdaWnd::Show_ContactsWnd(bool status)
{
    if (true) // XXX: replace with contacts wnd pointer
    {
        if (status)
            SetActiveSubdialog("eptContacts");
    }
}

void CUIPdaWnd::Draw()
{
    const bool began = BeginAspect43();
    inherited::Draw();
    if (ShadowOfChernobylMode)
        DrawUpdatedSections();
    //.	DrawUpdatedSections();
    DrawHint();
    if (UINoice)
        UINoice->Draw(); // over all
    EndAspect43(began);
}

void CUIPdaWnd::DrawHint()
{
    if (m_pActiveDialog == pUITaskWnd && pUITaskWnd)
        pUITaskWnd->DrawHint();
    else if (ShadowOfChernobylMode && pUISocEvents && m_pActiveDialog == pUISocEvents)
        pUISocEvents->DrawHint();
    else if (m_pActiveDialog == pUIMapWnd && pUIMapWnd)
        pUIMapWnd->DrawHint();
    else if (m_pActiveDialog == pUIRankingWnd && pUIRankingWnd)
        pUIRankingWnd->DrawHint();

    if (m_hint_wnd)
        m_hint_wnd->Draw();
}

bool CUIPdaWnd::NeedCursor() const
{
    if (m_pActiveDialog && m_pActiveDialog->IsUsingCursorRightNow())
       return true;

    return CUIDialogWnd::NeedCursor();
}

bool CUIPdaWnd::OnMouseAction(float x, float y, EUIMessages mouse_action)
{
    // Красная трубка на корпусе КПК Тени Чернобыля (нарисована в общей текстуре) закрывает КПК.
    if (ShadowOfChernobylMode && (mouse_action == WINDOW_LBUTTON_DOWN || mouse_action == WINDOW_LBUTTON_DB_CLICK))
    {
        const Fvector2 c = GetUICursor().GetCursorPosition();
        if (c.x >= 905.0f && c.x <= 950.0f && c.y >= 204.0f && c.y <= 294.0f)
        {
            HideDialog();
            return true;
        }
    }

    CUIDialogWnd::OnMouseAction(x, y, mouse_action);
    return true; // always true because StopAnyMove() == false
}

void CUIPdaWnd::DrawUpdatedSections()
{
    if (!m_soc_updated_sign || !m_soc_old_sign || m_soc_sign_places.empty())
        return;

    m_soc_updated_sign->Update();
    m_soc_old_sign->Update();

    Fvector2 tab_pos;
    UITabControl->GetAbsolutePos(tab_pos);

    const struct { u32 tab; u32 flag; } signs[] = {
        { eptQuests, pda_section::quests },
        { eptMap, pda_section::map },
        { eptDiary, pda_section::diary },
        { eptContacts, pda_section::contacts },
        { eptRanking, pda_section::ranking },
        { eptActorStatistic, pda_section::statistics },
        { eptEncyclopedia, pda_section::encyclopedia },
    };
    for (const auto& s : signs)
    {
        if (s.tab >= m_soc_sign_places.size())
            continue;
        CUIStatic* sign = (g_pda_info_state & s.flag) ? m_soc_updated_sign : m_soc_old_sign;
        Fvector2 pos = m_soc_sign_places[s.tab];
        pos.add(tab_pos);
        sign->SetWndPos(pos);
        sign->Draw();
    }
}

void CUIPdaWnd::PdaContentsChanged(u32 type, bool flash, bool force_update)
{
    // Окна КПК Тени Чернобыля есть только в одиночной игре.
    if (!ShadowOfChernobylMode || !pUISocEvents || !pUISocDiary || !pUISocContacts || !pUISocEncyclopedia)
        return;

    if (type == pda_section::encyclopedia)
    {
        if (force_update)
            pUISocEncyclopedia->ResetArticles();
        else
            pUISocEncyclopedia->ReloadArticles();
    }
    else if (type == pda_section::news)
    {
        pUISocDiary->AddNews();
        pUISocDiary->MarkNewsAsRead(pUISocDiary->IsShown());
    }
    else if (type == pda_section::quests)
    {
        pUISocEvents->Reload();
    }
    else if (type == pda_section::contacts)
    {
        pUISocContacts->Reload();
        flash = false;
    }
    else if (type == pda_section::journal || type == pda_section::info)
    {
        if (force_update)
            pUISocDiary->ResetJournal();
        else
            pUISocDiary->ReloadJournal();
    }

    if (flash)
    {
        g_pda_info_state |= type;
        CurrentGameUI()->UIMainIngameWnd->SetFlashIconState_(CUIMainIngameWnd::efiPdaTask, true);
    }
}

void CUIPdaWnd::UpdatePda()
{
    if (ShadowOfChernobylMode)
        return;

    if (pUILogsWnd)
        pUILogsWnd->UpdateNews();

    if (m_pActiveDialog == pUITaskWnd && pUITaskWnd)
    {
        pUITaskWnd->ReloadTaskInfo();
    }
}

void CUIPdaWnd::UpdateRankingWnd()
{
    if (pUIRankingWnd)
        pUIRankingWnd->Update();
}

void CUIPdaWnd::Reset()
{
    inherited::ResetAll();

    if (pUIMapWnd)
        pUIMapWnd->Reset();
    if (pUITaskWnd)
        pUITaskWnd->ResetAll();
    if (pUIFactionWarWnd)
        pUIFactionWarWnd->ResetAll();
    if (pUIActorInfo)
        pUIActorInfo->ResetAll();
    if (pUIRankingWnd)
        pUIRankingWnd->ResetAll();
    if (pUILogsWnd)
        pUILogsWnd->ResetAll();
    if (pUISocEvents)
        pUISocEvents->ResetAll();
    if (pUISocDiary)
        pUISocDiary->ResetAll();
    if (pUISocContacts)
        pUISocContacts->ResetAll();
    if (pUISocRanking)
        pUISocRanking->ResetAll();
    if (pUISocEncyclopedia)
        pUISocEncyclopedia->ResetAll();
}

void CUIPdaWnd::SetCaption(pcstr text)
{
    if (m_caption)
        m_caption->SetText(text);
}

void RearrangeTabButtons(CUITabControl* pTab)
{
    const auto& buttons = *pTab->GetButtonsVector();

    Fvector2 pos;
    pos.set(buttons.front()->GetWndPos());

    for (const auto& btn : buttons)
    {
        btn->SetWndPos(pos);
        btn->AdjustWidthToText();
        const float size_x = btn->GetWidth() + 30.0f;
        btn->SetWidth(size_x);
        pos.x += size_x - 6.0f;
    }

    pTab->SetWidth(pos.x + 5.0f);
    pos.x = pTab->GetWndPos().x - pos.x;
    pos.y = pTab->GetWndPos().y;
    pTab->SetWndPos(pos);
}

bool CUIPdaWnd::OnKeyboardAction(int dik, EUIMessages keyboard_action)
{
    if (inherited::OnKeyboardAction(dik, keyboard_action))
        return true;

    return false;
}

bool CUIPdaWnd::OnControllerAction(int axis, const ControllerAxisState& state, EUIMessages controller_action)
{
    if (inherited::OnControllerAction(axis, state, controller_action))
        return true;

    return false;
}
