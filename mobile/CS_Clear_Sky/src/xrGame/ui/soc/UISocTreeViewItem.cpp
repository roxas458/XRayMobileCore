//=============================================================================
//  Filename:   UITreeViewItem.cpp
//	Created by Roman E. Marchenko, vortex@gsc-game.kiev.ua
//	Copyright 2004. GSC Game World
//	---------------------------------------------------------------------------
//  TreeView Item class
//=============================================================================

#include "StdAfx.h"
#include "UISocTreeViewItem.h"
#include "xrUICore/ListWnd/UIListWnd.h"

#define UNREAD_COLOR 0xff00ff00
#define READ_COLOR 0xffffffff

//////////////////////////////////////////////////////////////////////////

// Смещение относительно родителя
const int subShift = 1;
const char* const treeItemBackgroundTexture = "ui\\ui_pda_over_list";
// Цвет непрочитанного элемента
static const u32 unreadColor = 0xff00ff00;

//////////////////////////////////////////////////////////////////////////

CUISocTreeViewItem::CUISocTreeViewItem() : isRoot(false), isOpened(false), iTextShift(0), pOwner(NULL), m_uUnreadedColor(UNREAD_COLOR), m_uReadedColor(READ_COLOR)
{
    AttachChild(&UIBkg);
    UIBkg.InitTexture(treeItemBackgroundTexture);
    UIBkg.TextureOff();
    UIBkg.SetTextureOffset(-20, 0);

    m_bManualSetColor = false;
    // CUIButton выравнивает текст по центру; элементы дерева Тени Чернобыля прижаты к левому краю.
    TextItemControl()->SetTextAlignment(CGameFont::alLeft);
}

//////////////////////////////////////////////////////////////////////////

static xr_vector<CUISocTreeViewItem*> s_pendingToggles;
// Строка с фокусом: убирается вместе со строкой (список очищают, не дожидаясь потери фокуса), иначе
// следующее получение фокуса обращалось бы к уничтоженной строке.
static CUISocTreeViewItem* s_prevFocusedItem = nullptr;

CUISocTreeViewItem::~CUISocTreeViewItem()
{
    if (s_prevFocusedItem == this)
        s_prevFocusedItem = nullptr;
    s_pendingToggles.erase(std::remove(s_pendingToggles.begin(), s_pendingToggles.end(), this), s_pendingToggles.end());
    DeleteAllSubItems();
}

void CUISocTreeViewItem::ProcessPendingToggles()
{
    while (!s_pendingToggles.empty())
    {
        CUISocTreeViewItem* item = s_pendingToggles.front();
        s_pendingToggles.erase(s_pendingToggles.begin());
        item->IsOpened() ? item->Close() : item->Open();
    }
}

//////////////////////////////////////////////////////////////////////////

void CUISocTreeViewItem::OnRootChanged()
{
    xr_string str;
    if (isRoot)
    {
        // Вставляем после последнего пробела перед текстом знак + или -
        str = GetText();

        xr_string::size_type pos = str.find_first_not_of(' ');
        if (xr_string::npos == pos)
            pos = 0;

        if (pos == 0)
        {
            ++iTextShift;
            str.insert(0, " ");
        }
        else
            --pos;

        if (isOpened)
            // Add minus sign
            str.replace(pos, 1, "-");
        else
            // Add plus sign
            str.replace(pos, 1, "+");

        inherited::SetText(str.c_str());
    }
    else
    {
        str = GetText();
        // Remove "+/-" sign
        xr_string::size_type pos = str.find_first_of("+-");

        if (pos == 0)
        {
            for (int i = 0; i < iTextShift; ++i)
                str.insert(pos, " ");
        }
        else
            str.replace(pos, 1, " ");

        inherited::SetText(str.c_str());
    }
}

//////////////////////////////////////////////////////////////////////////

void CUISocTreeViewItem::OnOpenClose()
{
    // Если мы не являемся узлом дерева, значит ничего не делаем
    if (!isRoot)
        return;

    xr_string str;

    str = GetText();
    xr_string::size_type pos = str.find_first_of("+-");

    if (xr_string::npos != pos)
    {
        if (isOpened)
            // Change minus sign to plus
            str.replace(pos, 1, "-");
        else
            // Change plus sign to minus
            str.replace(pos, 1, "+");
    }

    inherited::SetText(str.c_str());
}

//////////////////////////////////////////////////////////////////////////

void CUISocTreeViewItem::Open()
{
    // Если не рут или уже открыты, то ничего не делаем
    if (!isRoot || isOpened)
        return;
    isOpened = true;

    // Изменяем состояние
    OnOpenClose();

    // Аттачим все подэлементы к родтельскому листбоксу
    CUIListWnd* pList = smart_cast<CUIListWnd*>(GetParent());

    R_ASSERT(pList);
    if (!pList)
        return;

    int pos = pList->GetItemPos(this);

    for (SubItems_it it = vSubItems.begin(); it != vSubItems.end(); ++it)
    {
        pList->AddItem(*it, ++pos);
    }
}

//////////////////////////////////////////////////////////////////////////

void CUISocTreeViewItem::Close()
{
    // Если не рут или уже открыты, то ничего не делаем
    if (!isRoot || !isOpened)
        return;
    isOpened = false;

    // Изменяем состояние
    OnOpenClose();

    // Детачим все подэлементы
    CUIListWnd* pList = smart_cast<CUIListWnd*>(GetParent());

    R_ASSERT(pList);
    if (!pList)
        return;

    int pos;

    // Сначала все закрыть
    for (SubItems_it it = vSubItems.begin(); it != vSubItems.end(); ++it)
    {
        (*it)->Close();
    }

    // Затем все датачим
    for (SubItems_it it = vSubItems.begin(); it != vSubItems.end(); ++it)
    {
        pos = pList->GetItemPos(*it);
        pList->RemoveItem(pos);
    }
}

//////////////////////////////////////////////////////////////////////////

void CUISocTreeViewItem::AddItem(CUISocTreeViewItem* pItem)
{
    R_ASSERT(pItem);
    if (!pItem)
        return;

    pItem->SetTextShift(subShift + iTextShift);

    vSubItems.push_back(pItem);
    pItem->SetAutoDelete(false);

    pItem->SetOwner(this);
    pItem->SetText(pItem->GetText());
}

//////////////////////////////////////////////////////////////////////////

// вызывается из деструктора
void CUISocTreeViewItem::DeleteAllSubItems()
{
    for (auto* vSubItem : vSubItems)
    {
        if (!vSubItem->GetParent()) // удалям явно только если у саб айтема нету родителя, иначе он будет удален самим родителем
        {
            xr_delete(vSubItem);
        }
    }

    vSubItems.clear();
}

//////////////////////////////////////////////////////////////////////////

void CUISocTreeViewItem::SetRoot(bool set)
{
    if (isRoot)
        return;

    isRoot = set;
    OnRootChanged();
}

//////////////////////////////////////////////////////////////////////////

void CUISocTreeViewItem::SetText(LPCSTR str)
{
    xr_string s = str;
    xr_string::size_type pos = s.find_first_not_of(" +-");

    if (pos < static_cast<xr_string::size_type>(iTextShift))
    {
        for (u32 i = 0; i < iTextShift - pos; ++i)
            s.insert(0, " ");
    }
    else if (pos > static_cast<xr_string::size_type>(iTextShift))
    {
        s.erase(0, pos - iTextShift);
    }

    inherited::SetText(s.c_str());
}

//////////////////////////////////////////////////////////////////////////

void CUISocTreeViewItem::SendMessage(CUIWindow* pWnd, s16 msg, void* pData)
{
    if (pWnd == this && BUTTON_CLICKED == msg)
    {
        if (IsRoot())
        {
            if (std::find(s_pendingToggles.begin(), s_pendingToggles.end(), this) == s_pendingToggles.end())
                s_pendingToggles.push_back(this);
        }
        else
        {
            MarkArticleAsRead(true);
        }
    }
    else if (pWnd == this && WINDOW_FOCUS_RECEIVED == msg)
    {
        UIBkg.TextureOn();

        if (s_prevFocusedItem)
        {
            s_prevFocusedItem->UIBkg.TextureOff();
        }
        s_prevFocusedItem = this;
    }
    else if (pWnd == this && WINDOW_FOCUS_LOST == msg)
    {
        UIBkg.TextureOff();
        if (s_prevFocusedItem == this)
            s_prevFocusedItem = nullptr;
    }
    else
        inherited::SendMessage(pWnd, msg, pData);
}

//////////////////////////////////////////////////////////////////////////

CUISocTreeViewItem* CUISocTreeViewItem::Find(LPCSTR text) const
{
    // Пробегаемся по списку подчиненных элементов, и ищем элемент с заданным текстом
    // Если среди подч. эл-тов есть root'ы, то ищем рекурсивно в них
    CUISocTreeViewItem* pResult = NULL;
    xr_string caption;

    for (SubItems::const_iterator it = vSubItems.begin(); it != vSubItems.end(); ++it)
    {
        caption = (*it)->GetText();
        xr_string::size_type pos = caption.find_first_not_of(" +-");
        if (pos != xr_string::npos)
        {
            caption.erase(0, pos);
        }

        if (xr_strcmp(caption.c_str(), text) == 0)
            pResult = *it;

        if ((*it)->IsRoot() && !pResult)
            pResult = (*it)->Find(text);

        if (pResult)
            break;
    }

    return pResult;
}

//////////////////////////////////////////////////////////////////////////

CUISocTreeViewItem* CUISocTreeViewItem::Find(int value) const
{
    CUISocTreeViewItem* pResult = NULL;

    for (SubItems::const_iterator it = vSubItems.begin(); it != vSubItems.end(); ++it)
    {
        if ((*it)->GetValue() == value)
            pResult = *it;

        if ((*it)->IsRoot() && !pResult)
            pResult = (*it)->Find(value);

        if (pResult)
            break;
    }

    return pResult;
}

//////////////////////////////////////////////////////////////////////////

CUISocTreeViewItem* CUISocTreeViewItem::Find(CUISocTreeViewItem* pItem) const
{
    CUISocTreeViewItem* pResult = NULL;

    for (SubItems::const_iterator it = vSubItems.begin(); it != vSubItems.end(); ++it)
    {
        if ((*it)->IsRoot() && !pResult)
            pResult = (*it)->Find(pItem);
        else if (pItem == *it)
            pResult = *it;

        if (pResult)
            break;
    }

    return pResult;
}

//////////////////////////////////////////////////////////////////////////

xr_string CUISocTreeViewItem::GetHierarchyAsText()
{
    xr_string name;

    if (GetOwner())
    {
        name = GetOwner()->GetHierarchyAsText();
    }

    xr_string::size_type prevPos = name.size() + 1;
    name += static_cast<xr_string>("/") + static_cast<xr_string>(GetText());

    // Удаляем мусор: [ +-]
    xr_string::size_type pos = name.find_first_not_of("/ +-", prevPos);
    if (xr_string::npos != pos)
    {
        name.erase(prevPos, pos - prevPos);
    }

    return name;
}

//////////////////////////////////////////////////////////////////////////

void CUISocTreeViewItem::MarkArticleAsRead(bool value)
{
    // Если элемент рутовый, то мы его маркаем его, и все чилды
    if (IsRoot())
    {
        m_bArticleRead = value;
        if (!m_bManualSetColor)
            SetItemColor();

        for (SubItems_it it = vSubItems.begin(); it != vSubItems.end(); ++it)
        {
            (*it)->m_bArticleRead = value;
            (*it)->SetItemColor();
            if ((*it)->IsRoot())
                (*it)->MarkArticleAsRead(value);
        }
    }
    else
    {
        // Если же нет, то маркаем себя и говорим проверить свой парентовый элемент
        m_bArticleRead = value;
        if (!m_bManualSetColor)
            SetItemColor();
        CheckParentMark(GetOwner());
    }
}

//////////////////////////////////////////////////////////////////////////

void CUISocTreeViewItem::CheckParentMark(CUISocTreeViewItem* pOwner)
{
    // Берем рута, смотрим на его чилдов, и если среди них есть хоть 1
    // непрочитанный, то маркаем себя как непрочитанный, и  говорим провериться выше.
    bool f = false;
    if (pOwner && pOwner->IsRoot())
    {
        for (SubItems_it it = pOwner->vSubItems.begin(); it != pOwner->vSubItems.end(); ++it)
        {
            if (!(*it)->IsArticleReaded())
            {
                pOwner->m_bArticleRead = false;
                pOwner->SetItemColor();
                f = true;
            }
        }

        if (!f)
        {
            // Если мы тут, то все артиклы прочитанны, и можно маркнуть себя как прочитанная ветвь
            pOwner->m_bArticleRead = true;
            pOwner->SetItemColor();
        }

        pOwner->CheckParentMark(pOwner->GetOwner());
    }
}

//////////////////////////////////////////////////////////////////////////
// Standalone function for tree hierarchy creation
//////////////////////////////////////////////////////////////////////////

void CreateTreeBranch(shared_str nesting, shared_str leafName, CUIListWnd* pListToAdd, int leafProperty, CGameFont* pRootFont, u32 rootColor, CGameFont* pLeafFont, u32 leafColor,
                      bool markRead)
{
    // Nested function emulation
    class AddTreeTail_
    {
    private:
        CGameFont* pRootFnt;
        u32 rootItemColor;

    public:
        AddTreeTail_(CGameFont* f, u32 cl) : pRootFnt(f), rootItemColor(cl) {}

        CUISocTreeViewItem* operator()(GroupTree_it it, GroupTree& cont, CUISocTreeViewItem* pItemToIns)
        {
            // Вставляем иерархию разделов в энциклопедию
            CUISocTreeViewItem* pNewItem = NULL;

            for (GroupTree_it it2 = it; it2 != cont.end(); ++it2)
            {
                pNewItem = xr_new<CUISocTreeViewItem>();
                pItemToIns->AddItem(pNewItem);
                pNewItem->SetFont(pRootFnt);
                pNewItem->SetText((*it2).c_str());
                pNewItem->SetReadedColor(rootItemColor);
                pNewItem->SetRoot(true);
                pItemToIns = pNewItem;
            }

            return pNewItem;
        }
    } AddTreeTail(pRootFont, rootColor);

    //-----------------------------------------------------------------------------
    //  Function body
    //-----------------------------------------------------------------------------

    // Начинаем алгоритм определения группы вещи в иерархии энциклопедии
    R_ASSERT(nesting.c_str());
    R_ASSERT(pListToAdd);
    R_ASSERT(pLeafFont);
    R_ASSERT(pRootFont);
    xr_string group = nesting.c_str();

    // Парсим строку группы для определения вложенности
    GroupTree groupTree;

    xr_string::size_type pos;
    xr_string oneLevel;

    while (true)
    {
        pos = group.find('/');
        if (pos != xr_string::npos)
        {
            oneLevel.assign(group, 0, pos);
            shared_str str(oneLevel.c_str());
            groupTree.push_back(StringTable().translate(str));
            group.erase(0, pos + 1);
        }
        else
        {
            groupTree.push_back(StringTable().translate(group.c_str()));
            break;
        }
    }

    // Теперь ищем нет ли затребованных групп уже в наличии
    CUISocTreeViewItem *pTVItem = NULL, *pTVItemChilds = NULL;
    bool status = false;

    // Для всех рутовых элементов
    for (int i = 0; i < pListToAdd->GetItemsCount(); ++i)
    {
        pTVItem = smart_cast<CUISocTreeViewItem*>(pListToAdd->GetItem(i));
        R_ASSERT(pTVItem);

        pTVItem->Close();

        xr_string caption = pTVItem->GetText();
        // Remove "+" sign
        caption.erase(0, 1);

        // Ищем не содержит ли он данной иерархии и добавляем новые элементы если не найдено
        if (0 == xr_strcmp(caption.c_str(), groupTree.front().c_str()))
        {
            // Уже содержит. Надо искать глубже
            pTVItemChilds = pTVItem;
            for (GroupTree_it it = groupTree.begin() + 1; it != groupTree.end(); ++it)
            {
                pTVItem = pTVItemChilds->Find((*it).c_str());
                // Не нашли, надо вставлять хвост списка вложенности
                if (!pTVItem)
                {
                    pTVItemChilds = AddTreeTail(it, groupTree, pTVItemChilds);
                    status = true;
                    break;
                }
                pTVItemChilds = pTVItem;
            }
        }

        if (status)
            break;
    }

    // Прошли все существующее дерево, и не нашли? Тогда добавляем новую иерархию
    if (!pTVItemChilds)
    {
        pTVItemChilds = xr_new<CUISocTreeViewItem>();
        pTVItemChilds->SetFont(pRootFont);
        pTVItemChilds->SetText(groupTree.front().c_str());
        pTVItemChilds->SetReadedColor(rootColor);
        pTVItemChilds->SetRoot(true);
        pListToAdd->AddItem<CUISocTreeViewItem>(pTVItemChilds);

        // Если в списке вложенности 1 элемент, то хвоста нет, и соответственно ничего не добавляем
        if (groupTree.size() > 1)
            pTVItemChilds = AddTreeTail(groupTree.begin() + 1, groupTree, pTVItemChilds);
    }

    // К этому моменту pTVItemChilds обязательно должна быть не NULL
    R_ASSERT(pTVItemChilds);

    // Cначала проверяем нет ли записи с таким названием, и добавляем если нет
    //	if (!pTVItemChilds->Find(*name))
    //	{
    pTVItem = xr_new<CUISocTreeViewItem>();
    pTVItem->SetFont(pLeafFont);
    pTVItem->SetReadedColor(leafColor);
    pTVItem->SetText(StringTable().translate(leafName).c_str());
    pTVItem->SetValue(leafProperty);
    pTVItemChilds->AddItem(pTVItem);
    pTVItem->MarkArticleAsRead(markRead);
    //	}
}