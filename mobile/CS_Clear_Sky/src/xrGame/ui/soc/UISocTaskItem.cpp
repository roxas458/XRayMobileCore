#include "StdAfx.h"
#include "UISocTaskItem.h"
#include "ui/UIXmlInit.h"
#include "xrUICore/Buttons/UI3tButton.h"
#include "GameTask.h"
#include "UISocEventsWnd.h"
#include "xrUICore/EditBox/UIEditBoxEx.h"
#include "xrUICore/EditBox/UIEditBox.h"
#include "ui/UIInventoryUtilities.h"
#include "map_location.h"
#include "map_manager.h"
#include "Level.h"
#include "Actor.h"
#include "GametaskManager.h"
#include "xrUICore/XML/UITextureMaster.h"
#if defined(XR_PLATFORM_ANDROID)
#include "xrEngine/xr_input.h"
#endif

CUISocTaskItem::CUISocTaskItem(CUISocEventsWnd* w) : m_GameTask(NULL), m_TaskObjectiveIdx(u16(-1)), m_EventsWnd(w) {}

CUISocTaskItem::~CUISocTaskItem() {}

void CUISocTaskItem::SetGameTask(CGameTask* gt, u16 obj_idx)
{
    m_GameTask = gt;
    m_TaskObjectiveIdx = obj_idx;
}

void CUISocTaskItem::SendMessage(CUIWindow* pWnd, s16 msg, void* pData) { CUIWndCallback::OnEvent(pWnd, msg, pData); }

#if defined(XR_PLATFORM_ANDROID)
// Двойной щелчок пальцем движок не формирует (UIWindow.cpp, DoubleClickTime), и двойное касание цели не делало
// её отслеживаемой (красная стрелка), как двойной щелчок на ПК (19.10, бетатестер). Второе касание той же цели
// вскоре после первого считаем двойным здесь. Цель запоминается заданием и номером, а не строкой: первое касание
// показывает цель на карте и может перестроить список.
bool CUISocTaskItem::OnMouseAction(float x, float y, EUIMessages mouse_action)
{
    if ((mouse_action == WINDOW_LBUTTON_DOWN || mouse_action == WINDOW_LBUTTON_DB_CLICK) && pInput &&
        pInput->TouchIsPrimary())
    {
        constexpr u32 TOUCH_TAP_PAIR = 400; // как у предметов инвентаря (UICellItem.cpp)
        static const CGameTask* s_last_task = nullptr;
        static u16 s_last_idx = u16(-1);
        static u32 s_last_time = 0;
        const u32 now = Device.dwTimeContinual;
        const bool pair = s_last_task == m_GameTask && s_last_idx == m_TaskObjectiveIdx && now - s_last_time < TOUCH_TAP_PAIR;
        s_last_task = pair ? nullptr : m_GameTask;
        s_last_idx = m_TaskObjectiveIdx;
        s_last_time = now;
        if (pair)
            OnDbClick();
        mouse_action = WINDOW_LBUTTON_DOWN;
    }
    return inherited::OnMouseAction(x, y, mouse_action);
}
#endif

SGameTaskObjective* CUISocTaskItem::Objective() { return &m_GameTask->Objective(m_TaskObjectiveIdx); }

void CUISocTaskItem::Init()
{
    SetWindowName("job_item");
    Register(this);
    AddCallbackStr("job_item", BUTTON_CLICKED, fastdelegate::MakeDelegate(this, &CUISocTaskItem::OnItemClicked));
}

void CUISocTaskItem::OnItemClicked(CUIWindow*, void*) { m_EventsWnd->ShowDescription(GameTask(), ObjectiveIdx()); }

CUISocTaskRootItem::CUISocTaskRootItem(CUISocEventsWnd* w) : inherited(w) { Init(); }

CUISocTaskRootItem::~CUISocTaskRootItem() {}

void CUISocTaskRootItem::Init()
{
    inherited::Init();

    m_taskImage = xr_new<CUIStatic>("Static");
    m_taskImage->SetAutoDelete(true);
    AttachChild(m_taskImage);
    m_captionStatic = xr_new<CUIStatic>("Static");
    m_captionStatic->SetAutoDelete(true);
    AttachChild(m_captionStatic);
    m_remTimeStatic = xr_new<CUIStatic>("Static");
    m_remTimeStatic->SetAutoDelete(true);
    AttachChild(m_remTimeStatic);

    m_switchDescriptionBtn = xr_new<CUI3tButton>();
    m_switchDescriptionBtn->SetAutoDelete(true);
    AttachChild(m_switchDescriptionBtn);
    m_captionTime = xr_new<CUIStatic>("Static");
    m_captionTime->SetAutoDelete(true);
    AttachChild(m_captionTime);

    m_switchDescriptionBtn->SetWindowName("m_switchDescriptionBtn");
    Register(m_switchDescriptionBtn);
    AddCallbackStr("m_switchDescriptionBtn", BUTTON_CLICKED, fastdelegate::MakeDelegate(this, &CUISocTaskRootItem::OnSwitchDescriptionClicked));

    CUIXmlInit xml_init;
    CUIXml& uiXml = m_EventsWnd->m_ui_task_item_xml;
    xml_init.InitWindow(uiXml, "task_root_item", 0, this);

    xml_init.InitStatic(uiXml, "task_root_item:image", 0, m_taskImage);
    xml_init.InitStatic(uiXml, "task_root_item:caption", 0, m_captionStatic);
    xml_init.InitStatic(uiXml, "task_root_item:caption_time", 0, m_captionTime);
    xml_init.InitStatic(uiXml, "task_root_item:rem_time", 0, m_remTimeStatic);

    xml_init.Init3tButton(uiXml, "task_root_item:switch_description_btn", 0, m_switchDescriptionBtn);
}

void CUISocTaskRootItem::SetGameTask(CGameTask* gt, u16 obj_idx)
{
    inherited::SetGameTask(gt, obj_idx);

    CStringTable& stbl = StringTable();
    auto& obj = m_GameTask->Objective(m_TaskObjectiveIdx);

    m_taskImage->InitTexture(obj.m_icon_texture_name.c_str());

    // m_icon_rect хранит левый верхний угол и размер (в rb), а не правый нижний угол.
    const Frect& ir = obj.m_icon_rect;
    if (!CUITextureMaster::ItemExist(obj.m_icon_texture_name) && ir.rb.x > 0.0f && ir.rb.y > 0.0f)
        m_taskImage->GetUIStaticItem().SetTextureRect(Frect().set(ir.lt.x, ir.lt.y, ir.lt.x + ir.rb.x, ir.lt.y + ir.rb.y));
    m_taskImage->SetStretchTexture(true);

    m_captionStatic->SetText(stbl.translate(m_GameTask->m_Title).c_str());
    m_captionStatic->AdjustHeightToText();

    xr_string txt = "";
    txt += InventoryUtilities::GetDateAsString(gt->m_ReceiveTime, InventoryUtilities::edpDateToDay, '/', true).c_str();
    txt += " ";
    txt += InventoryUtilities::GetTimeAsString(gt->m_ReceiveTime, InventoryUtilities::etpTimeToMinutes).c_str();

    m_captionTime->SetText(txt.c_str());
    m_captionTime->SetWndPos(Fvector2().set(m_captionTime->GetWndPos().x, m_captionStatic->GetWndPos().y + m_captionStatic->GetHeight() + 3.0f));

    float h = _max(m_taskImage->GetWndPos().y + m_taskImage->GetHeight(), m_captionTime->GetWndPos().y + m_captionTime->GetHeight());
    h = _max(h, m_switchDescriptionBtn->GetWndPos().y + m_switchDescriptionBtn->GetHeight());
    SetHeight(h);

    m_curr_descr_mode = m_EventsWnd->GetDescriptionMode();
    if (m_curr_descr_mode)
        m_switchDescriptionBtn->InitTexture("ui_icons_newPDA_showtext");
    else
        m_switchDescriptionBtn->InitTexture("ui_icons_newPDA_showmap");

    m_remTimeStatic->Show(GameTask()->GetTaskState() == eTaskStateInProgress && (GameTask()->m_ReceiveTime != GameTask()->m_TimeToComplete));

    if (m_remTimeStatic->IsShown())
    {
        float _height = GetWndSize().y;
        Fvector2 _pos = m_captionTime->GetWndPos();
        _pos.y += m_captionTime->GetWndSize().y;
        _pos.x = m_remTimeStatic->GetWndPos().x;

        m_remTimeStatic->SetWndPos(_pos);

        _height = _max(_height, _pos.y + m_remTimeStatic->GetWndSize().y);
        SetHeight(_height);
    }
}

void CUISocTaskRootItem::Update()
{
    inherited::Update();

    if (m_curr_descr_mode != m_EventsWnd->GetDescriptionMode())
    {
        m_curr_descr_mode = m_EventsWnd->GetDescriptionMode();
        if (m_curr_descr_mode)
            m_switchDescriptionBtn->InitTexture("ui_icons_newPDA_showtext");
        else
            m_switchDescriptionBtn->InitTexture("ui_icons_newPDA_showmap");
    }


    if (m_remTimeStatic->IsShown())
    {
        string512 buff, buff2;
        InventoryUtilities::GetTimePeriodAsString(buff, sizeof(buff), Level().GetGameTime(), GameTask()->m_TimeToComplete);
        xr_sprintf(buff2, "%s %s", StringTable().translate("ui_st_time_remains").c_str(), buff);
        m_remTimeStatic->SetText(buff2);
    }
}

bool CUISocTaskRootItem::OnDbClick() { return true; }

void CUISocTaskRootItem::OnSwitchDescriptionClicked(CUIWindow*, void*)
{

    m_EventsWnd->SetDescriptionMode(!m_EventsWnd->GetDescriptionMode());
    OnItemClicked(this, NULL);
}

void CUISocTaskRootItem::MarkSelected(bool b) {}

CUISocTaskSubItem::CUISocTaskSubItem(CUISocEventsWnd* w) : inherited(w) { Init(); }

CUISocTaskSubItem::~CUISocTaskSubItem() {}

void CUISocTaskSubItem::Init()
{
    inherited::Init();
    CUIXml& uiXml = m_EventsWnd->m_ui_task_item_xml;

    m_stateStatic = xr_new<CUIStatic>("Static");
    m_stateStatic->SetAutoDelete(true);
    AttachChild(m_stateStatic);
    m_descriptionStatic = xr_new<CUIStatic>("Static");
    m_descriptionStatic->SetAutoDelete(true);
    AttachChild(m_descriptionStatic);
    m_ActiveObjectiveStatic = xr_new<CUIStatic>("Static");
    m_ActiveObjectiveStatic->SetAutoDelete(true);
    AttachChild(m_ActiveObjectiveStatic);
    m_showDescriptionBtn = xr_new<CUI3tButton>();
    m_showDescriptionBtn->SetAutoDelete(true);
    AttachChild(m_showDescriptionBtn);

    m_showDescriptionBtn->SetWindowName("m_showDescriptionBtn");
    Register(m_showDescriptionBtn);

    AddCallbackStr("m_showDescriptionBtn", BUTTON_CLICKED, fastdelegate::MakeDelegate(this, &CUISocTaskSubItem::OnShowDescriptionClicked));

    CUIXmlInit xml_init;
    xml_init.InitWindow(uiXml, "task_sub_item", 0, this);
    xml_init.InitStatic(uiXml, "task_sub_item:state_image", 0, m_stateStatic);
    xml_init.InitStatic(uiXml, "task_sub_item:description", 0, m_descriptionStatic);
    xml_init.InitStatic(uiXml, "task_sub_item:active_objecttive_image", 0, m_ActiveObjectiveStatic);
    xml_init.Init3tButton(uiXml, "task_sub_item:show_descr_btn", 0, m_showDescriptionBtn);

    m_active_color = xml_init.GetColor(uiXml, "task_sub_item:description:text_colors:active", 0, 0x00);
    m_failed_color = xml_init.GetColor(uiXml, "task_sub_item:description:text_colors:failed", 0, 0x00);
    m_accomplished_color = xml_init.GetColor(uiXml, "task_sub_item:description:text_colors:accomplished", 0, 0x00);
    m_skiped_color = xml_init.GetColor(uiXml, "task_sub_item:description:text_colors:skiped", 0, 0x00);
}

void CUISocTaskSubItem::SetGameTask(CGameTask* gt, u16 obj_idx)
{
    inherited::SetGameTask(gt, obj_idx);

    CStringTable& stbl = StringTable();
    auto& obj = m_GameTask->Objective(m_TaskObjectiveIdx);

    m_descriptionStatic->SetText(stbl.translate(obj.m_Description).c_str());
    m_descriptionStatic->AdjustHeightToText();
    float h = _max(m_ActiveObjectiveStatic->GetWndPos().y + m_ActiveObjectiveStatic->GetHeight(), m_descriptionStatic->GetWndPos().y + m_descriptionStatic->GetHeight());
    SetHeight(h);
    switch (obj.GetTaskState())
    {
        //.		case eTaskUserDefined:
    case eTaskStateInProgress:
        m_stateStatic->InitTexture("ui_icons_PDA_subtask_active");
        m_descriptionStatic->SetTextColor(m_active_color);
        break;
    case eTaskStateFail:
        m_stateStatic->InitTexture("ui_icons_PDA_subtask_failed");
        m_descriptionStatic->SetTextColor(m_failed_color);
        break;
    case eTaskStateCompleted:
        m_stateStatic->InitTexture("ui_icons_PDA_subtask_accomplished");
        m_descriptionStatic->SetTextColor(m_accomplished_color);
        break;
    default: break;
    };
}

void CUISocTaskSubItem::Update()
{
    inherited::Update();
    SGameTaskObjective* obj = &m_GameTask->Objective(m_TaskObjectiveIdx);
    const bool bIsActive = (Level().GameTaskManager().ActiveTask() == m_GameTask && m_GameTask->ActiveObjectiveIdx() == m_TaskObjectiveIdx);
    m_ActiveObjectiveStatic->Show(bIsActive);
    m_showDescriptionBtn->Show(m_EventsWnd->ItemHasDescription(this));
}

bool CUISocTaskSubItem::OnDbClick()
{
    SGameTaskObjective* obj = &m_GameTask->Objective(m_TaskObjectiveIdx);
    if (obj->GetTaskState() != eTaskStateInProgress)
        return true;

    const bool bIsActive = (Level().GameTaskManager().ActiveTask() == m_GameTask && m_GameTask->ActiveObjectiveIdx() == m_TaskObjectiveIdx);
    if (!bIsActive)
        Level().GameTaskManager().SetActiveTask(m_GameTask, m_TaskObjectiveIdx);
    return true;
}

void CUISocTaskSubItem::OnActiveObjectiveClicked() { m_EventsWnd->ShowDescription(GameTask(), ObjectiveIdx()); }

void CUISocTaskSubItem::OnShowDescriptionClicked(CUIWindow*, void*) { m_EventsWnd->ShowDescription(GameTask(), ObjectiveIdx()); }

void CUISocTaskSubItem::MarkSelected(bool b) { m_showDescriptionBtn->SetButtonState(b ? CUIButton::BUTTON_PUSHED : CUIButton::BUTTON_NORMAL); }
