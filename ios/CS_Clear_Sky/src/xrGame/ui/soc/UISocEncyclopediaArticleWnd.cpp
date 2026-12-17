#include "StdAfx.h"
#include "UISocEncyclopediaArticleWnd.h"
#include "xrUICore/Static/UIStatic.h"
#include "encyclopedia_article.h"
#include "ui/UIXmlInit.h"

CUISocEncyclopediaArticleWnd::CUISocEncyclopediaArticleWnd() : CUIWindow("CUISocEncyclopediaArticleWnd"), m_Article(NULL) {}

CUISocEncyclopediaArticleWnd::~CUISocEncyclopediaArticleWnd() {}

void CUISocEncyclopediaArticleWnd::Init(LPCSTR xml_name, LPCSTR start_from)
{
    CUIXml uiXml;
    bool xml_result = uiXml.Load(CONFIG_PATH, UI_PATH, UI_PATH_DEFAULT, xml_name);
    R_ASSERT3(xml_result, "xml file not found", xml_name);

    CUIXmlInit xml_init;

    string512 str;

    xr_strcpy(str, sizeof(str), start_from);
    xml_init.InitWindow(uiXml, str, 0, this);

    strconcat(sizeof(str), str, start_from, ":image");
    m_UIImage = xr_new<CUIStatic>("Static");
    m_UIImage->SetAutoDelete(true);
    xml_init.InitStatic(uiXml, str, 0, m_UIImage);
    AttachChild(m_UIImage);

    strconcat(sizeof(str), str, start_from, ":text_cont");
    m_UIText = xr_new<CUIStatic>("Static");
    m_UIText->SetAutoDelete(true);
    xml_init.InitStatic(uiXml, str, 0, m_UIText);
    AttachChild(m_UIText);
}

void CUISocEncyclopediaArticleWnd::SetArticle(CEncyclopediaArticle* article)
{
    CUIStatic& image = article->data()->image;
    if (image.GetShader() && image.GetShader()->inited())
    {
        m_UIImage->SetShader(image.GetShader());
        m_UIImage->GetUIStaticItem().SetTextureRect(image.GetUIStaticItem().GetTextureRect());
        m_UIImage->SetWndSize(image.GetWndSize());

        float img_x = (GetWidth() - m_UIImage->GetWidth()) / 2.0f;
        img_x = _max(0.0f, img_x);
        m_UIImage->SetWndPos(Fvector2().set(img_x, m_UIImage->GetWndPos().y));
    };
    m_UIText->SetTextST(article->data()->text.c_str());
    m_UIText->AdjustHeightToText();

    AdjustLauout();
}

void CUISocEncyclopediaArticleWnd::AdjustLauout()
{
    m_UIText->SetWndPos(Fvector2().set(m_UIText->GetWndPos().x, m_UIImage->GetWndPos().y + m_UIImage->GetHeight()));
    SetHeight(m_UIImage->GetWndPos().y + m_UIImage->GetHeight() + m_UIText->GetHeight());
}

void CUISocEncyclopediaArticleWnd::SetArticle(LPCSTR article)
{
    CEncyclopediaArticle A;
    A.Load(article);
    SetArticle(&A);
}
