#include "StdAfx.h"
#include "UISocEventsWnd.h"
#include "xrUICore/Windows/UIFrameWindow.h"
#include "xrUICore/Windows/UIFrameLineWnd.h"
#include "xrUICore/Static/UIAnimatedStatic.h"
#include "ui/UIMapWnd.h"
#include "xrUICore/ScrollView/UIScrollView.h"
#include "xrUICore/TabControl/UITabControl.h"
#include "UISocTaskDescrWnd.h"
#include "xrUICore/Buttons/UI3tButton.h"
#include "HUDManager.h"
#include "Level.h"
#include "Actor.h"
#include "GametaskManager.h"
#include "GameTask.h"
#include "map_manager.h"
#include "map_location.h"
#include "UISocTaskItem.h"
#include "alife_registry_wrappers.h"
#include "encyclopedia_article.h"

CUISocEventsWnd::CUISocEventsWnd() : CUIWindow("CUISocEventsWnd") { m_flags.zero(); }

CUISocEventsWnd::~CUISocEventsWnd()
{
    delete_data(m_UIMapWnd);
    delete_data(m_UITaskInfoWnd);
}

void CUISocEventsWnd::Init()
{
    CUIXml uiXml;
    bool xml_result = uiXml.Load(CONFIG_PATH, UI_PATH, UI_PATH_DEFAULT, "pda_events.xml");
    R_ASSERT3(xml_result, "xml file not found", "pda_events.xml");

    CUIXmlInit xml_init;
    xml_init.InitWindow(uiXml, "main_wnd", 0, this);

    m_UILeftFrame = xr_new<CUIFrameWindow>("FrameWindow");
    m_UILeftFrame->SetAutoDelete(true);
    AttachChild(m_UILeftFrame);
    xml_init.InitFrameWindow(uiXml, "main_wnd:left_frame", 0, m_UILeftFrame);

    m_UILeftHeader = xr_new<CUIFrameLineWnd>("FrameLine");
    m_UILeftHeader->SetAutoDelete(true);
    m_UILeftFrame->AttachChild(m_UILeftHeader);
    xml_init.InitFrameLine(uiXml, "main_wnd:left_frame:left_frame_header", 0, m_UILeftHeader);

    if (uiXml.NavigateToNode("main_wnd:left_frame:left_frame_header:anim_static"))
    {
        m_UIAnimation = xr_new<CUIAnimatedStatic>();
        m_UIAnimation->SetAutoDelete(true);
        xml_init.InitAnimatedStatic(uiXml, "main_wnd:left_frame:left_frame_header:anim_static", 0, m_UIAnimation);
        m_UILeftHeader->AttachChild(m_UIAnimation);
    }

    m_UIRightWnd = xr_new<CUIWindow>("Window");
    m_UIRightWnd->SetAutoDelete(true);
    AttachChild(m_UIRightWnd);
    xml_init.InitWindow(uiXml, "main_wnd:right_frame", 0, m_UIRightWnd);

    m_UIMapWnd = xr_new<CUIMapWnd>(nullptr);
    m_UIMapWnd->SetAutoDelete(false);
    m_UIMapWnd->Init("pda_events.xml", "main_wnd:right_frame:map_wnd", false);

    m_UITaskInfoWnd = xr_new<CUISocTaskDescrWnd>();
    m_UITaskInfoWnd->SetAutoDelete(false);
    m_UITaskInfoWnd->Init(&uiXml, "main_wnd:right_frame:task_descr_view");

    m_ListWnd = xr_new<CUIScrollView>();
    m_ListWnd->SetAutoDelete(true);
    m_UILeftFrame->AttachChild(m_ListWnd);
    xml_init.InitScrollView(uiXml, "main_wnd:left_frame:list", 0, m_ListWnd);

    m_TaskFilter = xr_new<CUITabControl>();
    m_TaskFilter->SetAutoDelete(true);
    m_UILeftFrame->AttachChild(m_TaskFilter);
    xml_init.InitTabControl(uiXml, "main_wnd:left_frame:filter_tab", 0, m_TaskFilter, true, true);
    m_TaskFilter->SetWindowName("filter_tab");
    Register(m_TaskFilter);
    AddCallbackStr("filter_tab", TAB_CHANGED, fastdelegate::MakeDelegate(this, &CUISocEventsWnd::OnFilterChanged));

    m_currFilter = eActiveTask;
    SetDescriptionMode(true);

    m_ui_task_item_xml.Load(CONFIG_PATH, UI_PATH, UI_PATH_DEFAULT, "job_item.xml");
}

void CUISocEventsWnd::Update()
{
    if (m_flags.test(flNeedReload))
    {
        ReloadList(false);
        m_flags.set(flNeedReload, FALSE);
    }
    inherited::Update();
}

void CUISocEventsWnd::Draw() { inherited::Draw(); }

void CUISocEventsWnd::SendMessage(CUIWindow* pWnd, s16 msg, void* pData) { CUIWndCallback::OnEvent(pWnd, msg, pData); }

void CUISocEventsWnd::OnFilterChanged(CUIWindow* w, void*)
{
    m_currFilter = (ETaskFilters)m_TaskFilter->GetActiveIndex();
    ReloadList(false);
    if (!GetDescriptionMode())
        SetDescriptionMode(true);
}

void CUISocEventsWnd::Reload() { m_flags.set(flNeedReload, TRUE); }

void CUISocEventsWnd::ReloadList(bool bClearOnly)
{
    m_ListWnd->Clear();
    if (bClearOnly)
        return;
    if (!g_actor)
        return;

    vGameTasks& tasks = Level().GameTaskManager().GetGameTasks();
    xr_vector<CGameTask*> game_tasks;
    for (const auto& it : tasks)
    {
        CGameTask* task = it.game_task;
        R_ASSERT(task);
        R_ASSERT(task->GetObjectivesCount() > 0);
        if (Filter(task))
            game_tasks.push_back(task);
    }

    if (m_currFilter == eActiveTask)
        std::sort(game_tasks.begin(), game_tasks.end(), [](const auto& a, const auto& b) {
            if (a->m_priority == b->m_priority)
                return a->m_ReceiveTime > b->m_ReceiveTime;
            return a->m_priority < b->m_priority;
        });

    for (const auto& task : game_tasks)
    {
        CUISocTaskItem* pTaskItem = NULL;
        /*
                if(task->m_Objectives[0].TaskState()==eTaskUserDefined)
                {
                    VERIFY				(task->m_Objectives.size()==1);
                    pTaskItem			= xr_new<CUISocUserTaskItem>(this);
                    pTaskItem->SetGameTask			(task, 0);
                    m_ListWnd->AddWindow			(pTaskItem,true);
                }else
        */
        u32 visible_objectives = 0;
        // Тень Чернобыля: в оригинале показаны все подзадачи («Принести заказчику обещанное» и др.).
        if (ShadowOfChernobylMode || task->GetTaskState() != eTaskStateInProgress || task->GetObjectivesCount() <= 2)
        {
            visible_objectives = task->GetObjectivesCount();
        }
        else
        {
            for (u32 i = 0; i < task->GetObjectivesCount(); i++)
            {
                auto& it = task->Objective(i);
                if (it.GetTaskState() != eTaskStateInProgress)
                    visible_objectives = i + 1;
            }
            if (visible_objectives < 2)
                visible_objectives = 2;
            else if (visible_objectives < task->GetObjectivesCount())
                visible_objectives++;
        }

        for (u32 i = 0; i < visible_objectives; ++i)
        {
            if (i == 0)
            {
                pTaskItem = xr_new<CUISocTaskRootItem>(this);
            }
            else
            {
                pTaskItem = xr_new<CUISocTaskSubItem>(this);
            }
            pTaskItem->SetGameTask(task, (u16)i);
            m_ListWnd->AddWindow(pTaskItem, true);
        }
    }
}

void CUISocEventsWnd::Show(bool status)
{
    inherited::Show(status);

    // хз почему, но если сделать Show для m_UIMapWnd, который не приаттачен к родителю - на нём пропадают LevelMap, причину не нашел, будет пока костыль

    if (!GetDescriptionMode())
        m_UIRightWnd->AttachChild(m_UIMapWnd);

    m_UIMapWnd->Show(status);
    m_UITaskInfoWnd->Show(status);

    if (!GetDescriptionMode())
        if (m_UIRightWnd->IsChild(m_UIMapWnd))
            m_UIRightWnd->DetachChild(m_UIMapWnd);

    ReloadList(status == false);
}

bool CUISocEventsWnd::Filter(CGameTask* t)
{
    ETaskState task_state = t->GetTaskState();
    //	bool bprimary_only			= m_primary_or_all_filter_btn->GetCheck();

    return (false /*m_currFilter==eOwnTask && task_state==eTaskUserDefined*/) ||
        ((true /*!bprimary_only || (bprimary_only && t->m_is_task_general)*/) &&
         ((m_currFilter == eAccomplishedTask && task_state == eTaskStateCompleted) || (m_currFilter == eFailedTask && task_state == eTaskStateFail) ||
          (m_currFilter == eActiveTask && task_state == eTaskStateInProgress)));
}

void CUISocEventsWnd::SetDescriptionMode(bool bMap)
{
    if (bMap)
    {
        if (m_UIRightWnd->IsChild(m_UITaskInfoWnd))
            m_UIRightWnd->DetachChild(m_UITaskInfoWnd);
        m_UIRightWnd->AttachChild(m_UIMapWnd);
    }
    else
    {
        if (m_UIRightWnd->IsChild(m_UIMapWnd))
            m_UIRightWnd->DetachChild(m_UIMapWnd);
        m_UIRightWnd->AttachChild(m_UITaskInfoWnd);
    }
    m_flags.set(flMapMode, bMap);
}

bool CUISocEventsWnd::GetDescriptionMode() { return !!m_flags.test(flMapMode); }

void CUISocEventsWnd::ShowDescription(CGameTask* t, int idx)
{
    if (GetDescriptionMode())
    { // map
        SGameTaskObjective& o = t->Objective(idx);
        CMapLocation* ml = o.LinkedMapLocation();

        if (ml && ml->SpotEnabled())
            m_UIMapWnd->SetTargetMap(ml->GetLevelName(), ml->GetPosition(), true);

        int sz = m_ListWnd->GetSize();

        for (int i = 0; i < sz; ++i)
        {
            CUISocTaskItem* itm = (CUISocTaskItem*)m_ListWnd->GetItem(i);

            if ((itm->GameTask() == t) && (itm->ObjectiveIdx() == idx))
                itm->MarkSelected(true);
            else
                itm->MarkSelected(false);
        }
    }
    else
    { // articles
        SGameTaskObjective& o = t->Objective(0);

        m_UITaskInfoWnd->ClearAll();

        {
            // Для разбора пустого описания задания: что есть у задания и в реестре статей.
            const ARTICLE_VECTOR* reg = Actor()->encyclopedia_registry->registry().objects_ptr();
            u32 task_articles = 0;
            if (reg)
                for (const auto& a : *reg)
                    if (ARTICLE_DATA::eTaskArticle == a.article_type)
                        ++task_articles;
            Msg("* Описание задания [%s]: статья цели [%s], статей в реестре %u, из них заданий %u", t->m_ID.c_str(),
                o.m_article_id.c_str(), reg ? u32(reg->size()) : 0u, task_articles);
        }

        // Статья задания (текст и фото) -- по её имени из описания задания, а не только из реестра статей игрока:
        // в сохранениях и при выдаче задания скриптом её в реестре может не быть, и справа оставалось пусто.
        shared_str shown_article;
        if (o.m_article_id.size())
        {
            CEncyclopediaArticle A;
            A.Load(o.m_article_id);
            if (A.data())
            {
                m_UITaskInfoWnd->AddArticle(&A);
                shown_article = o.m_article_id;
            }
        }

        if (Actor()->encyclopedia_registry->registry().objects_ptr())
        {
            ARTICLE_VECTOR::const_iterator it = Actor()->encyclopedia_registry->registry().objects_ptr()->begin();

            for (; it != Actor()->encyclopedia_registry->registry().objects_ptr()->end(); ++it)
            {
                if (ARTICLE_DATA::eTaskArticle == it->article_type)
                {
                    CEncyclopediaArticle A;
                    A.Load(it->article_id);

                    if (shown_article.size() && it->article_id == shown_article)
                        continue; // уже показана выше
                    if (t->m_ID == A.data()->group)
                    {
                        m_UITaskInfoWnd->AddArticle(&A);
                    }
                    else if (o.m_article_id.size() && it->article_id == o.m_article_id)
                    {
                        m_UITaskInfoWnd->AddArticle(&A);
                    }
                }
            }
        }
    }
}

bool CUISocEventsWnd::ItemHasDescription(CUISocTaskItem* itm)
{
    if (itm->ObjectiveIdx() == 0) // root
    {
        bool bHasLocation = false;
        for (u16 i = 0; i < itm->GameTask()->GetObjectivesCount(); ++i)
            bHasLocation = bHasLocation || itm->GameTask()->Objective(i).LinkedMapLocation();
        return bHasLocation;
    }
    else
    {
        SGameTaskObjective* obj = itm->Objective();
        CMapLocation* ml = obj->LinkedMapLocation();
        bool bHasLocation = (NULL != ml);
        bool bIsMapMode = GetDescriptionMode();
        bool b = (bIsMapMode && bHasLocation && ml->SpotEnabled());
        return b;
    }
}
void CUISocEventsWnd::Reset()
{
    inherited::Reset();
    Reload();
}

// Описание метки на карте КПК рисуется поверх всего окна (карта лежит внутри вкладки «Задачи»).
void CUISocEventsWnd::DrawHint()
{
    if (m_UIMapWnd && GetDescriptionMode())
        m_UIMapWnd->DrawHint();
}
