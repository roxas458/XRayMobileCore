
#pragma once

#include "xrUICore/Windows/UIWindow.h"

class CUIFrameWindow;
class CUIFrameLineWnd;
class CUIStatic;
class CUIAnimatedStatic;
class CUIScrollView;
class CPda;

class CUISocPdaContactsWnd : public CUIWindow
{
private:
    typedef CUIWindow inherited;
    enum
    {
        flNeedUpdate = (1 << 0),
    };
    Flags8 m_flags;

public:
    CUISocPdaContactsWnd();
    virtual ~CUISocPdaContactsWnd();

    void Init();

    virtual void Update();
    virtual void Reset();

    virtual void Show(bool status);

    void AddContact(CPda* pda, u16 owner_id);
    void RemoveContact(CPda* pda);
    void RemoveAll();
    void Reload();

    CUIScrollView* UIListWnd;
    CUIScrollView* UIDetailsWnd;

protected:
    CUIFrameWindow* UIFrameContacts;
    CUIFrameLineWnd* UIContactsHeader;
    CUIFrameWindow* UIRightFrame;
    CUIFrameLineWnd* UIRightFrameHeader;
    CUIAnimatedStatic* UIAnimation;
};

#include "UISocPdaListItem.h"
class CUISocPdaContactItem : public CUISocPdaListItem, public CUISelectable
{
    CUISocPdaContactsWnd* m_cw;

public:
    CUISocPdaContactItem(CUISocPdaContactsWnd* cw) { m_cw = cw; }
    virtual ~CUISocPdaContactItem();
    virtual void SetSelected(bool b);
    virtual bool OnMouseDown(int mouse_btn);
};