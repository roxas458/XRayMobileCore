#pragma once

#include "xrUICore/Windows/UIWindow.h"
class CUIStatic;
class CUIXml;
struct GAME_NEWS_DATA;

class CUISocNewsItemWnd : public CUIWindow
{
    typedef CUIWindow inherited;
    CUIStatic* m_UIText;
    CUIStatic* m_UITextDate;
    CUIStatic* m_UIImage;

public:
    CUISocNewsItemWnd();
    virtual ~CUISocNewsItemWnd();
    void Init(CUIXml& uiXml, LPCSTR start_from);
    void Setup(GAME_NEWS_DATA& news_data);
};
