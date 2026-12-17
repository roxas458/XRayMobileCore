#include "StdAfx.h"
#include "UISocTaskDescrWnd.h"
#include "ui/UIXmlInit.h"
#include "xrUICore/Windows/UIFrameWindow.h"
#include "xrUICore/Windows/UIFrameLineWnd.h"
#include "xrUICore/ScrollView/UIScrollView.h"
#include "UISocEncyclopediaArticleWnd.h"
#include "encyclopedia_article.h"

CUISocTaskDescrWnd::CUISocTaskDescrWnd() : CUIWindow("CUISocTaskDescrWnd") {}

CUISocTaskDescrWnd::~CUISocTaskDescrWnd() {}

void CUISocTaskDescrWnd::Init(CUIXml* doc, LPCSTR start_from)
{
    CUIXmlInit xml_init;

    xml_init.InitWindow(*doc, start_from, 0, this);

    string512 str;

    m_UIMainFrame = xr_new<CUIFrameWindow>("FrameWindow");
    m_UIMainFrame->SetAutoDelete(true);
    AttachChild(m_UIMainFrame);

    strconcat(sizeof(str), str, start_from, ":main_frame");
    xml_init.InitFrameWindow(*doc, str, 0, m_UIMainFrame);

    //.	strconcat				(str,start_from,":main_frame");
    //.	xml_init.InitAutoStaticGroup(*doc, str, m_UIMainFrame);

    m_UIMainHeader = xr_new<CUIFrameLineWnd>("FrameLine");
    m_UIMainHeader->SetAutoDelete(true);
    m_UIMainFrame->AttachChild(m_UIMainHeader);
    strconcat(sizeof(str), str, start_from, ":main_frame:header_frame_line");
    xml_init.InitFrameLine(*doc, str, 0, m_UIMainHeader);

    m_UITaskInfoWnd = xr_new<CUIScrollView>();
    m_UITaskInfoWnd->SetAutoDelete(true);
    m_UIMainFrame->AttachChild(m_UITaskInfoWnd);
    strconcat(sizeof(str), str, start_from, ":main_frame:scroll_view");
    xml_init.InitScrollView(*doc, str, 0, m_UITaskInfoWnd);
}

void CUISocTaskDescrWnd::Draw() { inherited::Draw(); }

void CUISocTaskDescrWnd::ClearAll() { m_UITaskInfoWnd->Clear(); }

void CUISocTaskDescrWnd::AddArticle(LPCSTR article)
{
    CUISocEncyclopediaArticleWnd* article_info = xr_new<CUISocEncyclopediaArticleWnd>();
    article_info->Init("encyclopedia_item.xml", "events_wnd:objective_item");
    article_info->SetArticle(article);
    m_UITaskInfoWnd->AddWindow(article_info, true);
}

void CUISocTaskDescrWnd::AddArticle(CEncyclopediaArticle* article)
{
    CUISocEncyclopediaArticleWnd* article_info = xr_new<CUISocEncyclopediaArticleWnd>();
    article_info->Init("encyclopedia_item.xml", "events_wnd:objective_item");
    article_info->SetArticle(article);
    m_UITaskInfoWnd->AddWindow(article_info, true);
}