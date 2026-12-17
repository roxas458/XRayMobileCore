#pragma once
#include "xrUICore/Windows/UIWindow.h"

class CUIStatic;
class CEncyclopediaArticle;

class CUISocEncyclopediaArticleWnd : public CUIWindow
{
    typedef CUIWindow inherited;

    CUIStatic* m_UIImage;
    CUIStatic* m_UIText;
    CEncyclopediaArticle* m_Article;

protected:
    void AdjustLauout();

public:
    CUISocEncyclopediaArticleWnd();
    virtual ~CUISocEncyclopediaArticleWnd();
    void Init(LPCSTR xml_name, LPCSTR start_from);
    void SetArticle(CEncyclopediaArticle*);
    void SetArticle(LPCSTR);
};