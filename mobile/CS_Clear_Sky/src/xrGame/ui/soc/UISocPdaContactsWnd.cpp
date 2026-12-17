#include "StdAfx.h"
#include "UISocPdaContactsWnd.h"
#include "UISocPdaAux.h"
#include "PDA.h"
#include "ui/UIXmlInit.h"
#include "Actor.h"
#include "xrUICore/Windows/UIFrameWindow.h"
#include "xrUICore/Windows/UIFrameLineWnd.h"
#include "xrUICore/Static/UIAnimatedStatic.h"
#include "xrUICore/ScrollView/UIScrollView.h"
#include "Actor.h"

#define PDA_CONTACT_HEIGHT 70

#define PDA_CONTACTS_XML "pda_contacts_new.xml"

CUISocPdaContactsWnd::CUISocPdaContactsWnd() : CUIWindow("CUISocPdaContactsWnd") { m_flags.zero(); }

CUISocPdaContactsWnd::~CUISocPdaContactsWnd() {}

void CUISocPdaContactsWnd::Show(bool status)
{
    inherited::Show(status);
    if (status)
        UIDetailsWnd->Clear();
}

void CUISocPdaContactsWnd::Init()
{
    CUIXml uiXml;
    bool xml_result = uiXml.Load(CONFIG_PATH, UI_PATH, UI_PATH_DEFAULT, PDA_CONTACTS_XML);
    R_ASSERT3(xml_result, "xml file not found", PDA_CONTACTS_XML);

    CUIXmlInit xml_init;

    xml_init.InitWindow(uiXml, "main_wnd", 0, this);

    UIFrameContacts = xr_new<CUIFrameWindow>("FrameWindow");
    UIFrameContacts->SetAutoDelete(true);
    AttachChild(UIFrameContacts);
    xml_init.InitFrameWindow(uiXml, "left_frame_window", 0, UIFrameContacts);

    UIContactsHeader = xr_new<CUIFrameLineWnd>("FrameLine");
    UIContactsHeader->SetAutoDelete(true);
    UIFrameContacts->AttachChild(UIContactsHeader);
    xml_init.InitFrameLine(uiXml, "left_frame_line", 0, UIContactsHeader);

    UIRightFrame = xr_new<CUIFrameWindow>("FrameWindow");
    UIRightFrame->SetAutoDelete(true);
    AttachChild(UIRightFrame);
    xml_init.InitFrameWindow(uiXml, "right_frame_window", 0, UIRightFrame);

    UIRightFrameHeader = xr_new<CUIFrameLineWnd>("FrameLine");
    UIRightFrameHeader->SetAutoDelete(true);
    UIRightFrame->AttachChild(UIRightFrameHeader);
    xml_init.InitFrameLine(uiXml, "right_frame_line", 0, UIRightFrameHeader);

    if (uiXml.NavigateToNode("a_static"))
    {
        UIAnimation = xr_new<CUIAnimatedStatic>();
        UIAnimation->SetAutoDelete(true);
        UIContactsHeader->AttachChild(UIAnimation);
        xml_init.InitAnimatedStatic(uiXml, "a_static", 0, UIAnimation);
    }

    UIListWnd = xr_new<CUIScrollView>();
    UIListWnd->SetAutoDelete(true);
    UIFrameContacts->AttachChild(UIListWnd);
    xml_init.InitScrollView(uiXml, "list", 0, UIListWnd);

    UIDetailsWnd = xr_new<CUIScrollView>();
    UIDetailsWnd->SetAutoDelete(true);
    UIRightFrame->AttachChild(UIDetailsWnd);
    xml_init.InitScrollView(uiXml, "detail_list", 0, UIDetailsWnd);

    CUIXmlInit::InitAutoStaticGroup(uiXml, "left_auto_static", 0, UIFrameContacts);
    CUIXmlInit::InitAutoStaticGroup(uiXml, "right_auto_static", 0, UIRightFrame);
}

void CUISocPdaContactsWnd::Update()
{
    if (TRUE == m_flags.test(flNeedUpdate))
    {
        RemoveAll();

        CPda* pPda = Actor()->GetPDA();
        if (!pPda)
        {
            m_flags.set(flNeedUpdate, FALSE); // КПК нет: список пуст, перестраивать нечего (Reload() вернёт флаг)
            return;
        }

        xr_vector<CPda*> m_pda_list;
        pPda->ActivePDAContacts(m_pda_list);

        for (CPda* pda : m_pda_list)
            AddContact(pda, pda->GetOriginalOwnerID());

        m_flags.set(flNeedUpdate, FALSE);
    }
    inherited::Update();
}

void CUISocPdaContactsWnd::AddContact(CPda* pda, u16 owner_id)
{
    VERIFY(pda);

    auto pItem = xr_new<CUISocPdaContactItem>(this);
    UIListWnd->AddWindow(pItem, true);
    pItem->Init(0, 0, UIListWnd->GetWidth(), 85);
    IGameObject* pObject = Level().Objects.net_Find(owner_id);
    pItem->InitCharacter(smart_cast<CInventoryOwner*>(pObject));
    pItem->m_data = (void*)pda;
}

void CUISocPdaContactsWnd::RemoveContact(CPda* pda)
{
    u32 cnt = UIListWnd->GetSize();

    for (u32 i = 0; i < cnt; ++i)
    {
        CUIWindow* w = UIListWnd->GetItem(i);
        CUISocPdaContactItem* itm = (CUISocPdaContactItem*)(w);

        if (itm->m_data == (void*)pda)
        {
            if (itm->GetSelected())
                UIDetailsWnd->Clear();
            UIListWnd->RemoveWindow(w);
            return;
        }
    }
}

//удалить все контакты из списка
void CUISocPdaContactsWnd::RemoveAll()
{
    UIListWnd->Clear();
    UIDetailsWnd->Clear();
}

void CUISocPdaContactsWnd::Reload() { m_flags.set(flNeedUpdate, TRUE); }

void CUISocPdaContactsWnd::Reset()
{
    inherited::Reset();
    Reload();
}

CUISocPdaContactItem::~CUISocPdaContactItem() {}

extern CSE_ALifeTraderAbstract* ch_info_get_from_id(u16 id);

#include "ui/UICharacterInfo.h"
#include "game_object_space.h"

void CUISocPdaContactItem::SetSelected(bool b)
{
    CUISelectable::SetSelected(b);
    if (b)
    {
        m_cw->UIDetailsWnd->Clear();

        CCharacterInfo chInfo;
        CSE_ALifeTraderAbstract* T = ch_info_get_from_id(UIInfo->OwnerID());
        if (!T)
            return;
        chInfo.Init(T);

        CUIStatic* pSt = xr_new<CUIStatic>("Static");

        pSt->SetText(StringTable().translate(chInfo.Bio().c_str()).c_str());
        pSt->SetTextComplexMode(true);
        pSt->SetWidth(m_cw->UIDetailsWnd->GetDesiredChildWidth());
        pSt->AdjustHeightToText();

        if (m_cw->UIDetailsWnd->GetFont())
            pSt->SetFont(m_cw->UIDetailsWnd->GetFont());

        m_cw->UIDetailsWnd->AddWindow(pSt, true);

    }
}

bool CUISocPdaContactItem::OnMouseDown(int mouse_btn)
{
    if (mouse_btn == MOUSE_1)
    {
        m_cw->UIListWnd->SetSelected(this);
        return true;
    }
    return false;
}
