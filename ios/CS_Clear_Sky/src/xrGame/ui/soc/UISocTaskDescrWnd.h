#pragma once
#include "xrUICore/Windows/UIWindow.h"

class CUIScrollView;
class CUIFrameWindow;
class CUIFrameLineWnd;
class CUIXml;
class CEncyclopediaArticle;

class CUISocTaskDescrWnd : public CUIWindow
{
    typedef CUIWindow inherited;

protected:
    CUIScrollView* m_UITaskInfoWnd;
    CUIFrameWindow* m_UIMainFrame;
    CUIFrameLineWnd* m_UIMainHeader;

public:
    CUISocTaskDescrWnd();
    virtual ~CUISocTaskDescrWnd();
    virtual void Draw();
    void Init(CUIXml* doc, LPCSTR start_from);
    void ClearAll();
    void AddArticle(LPCSTR article);
    void AddArticle(CEncyclopediaArticle* article);
};