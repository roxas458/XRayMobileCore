#include "StdAfx.h"
#include "UISocNewsItemWnd.h"
#include "ui/UIXmlInit.h"
#include "xrUICore/Static/UIStatic.h"
#include "game_news.h"
#include "date_time.h"
#include "xrEngine/StringTable/StringTable.h"

CUISocNewsItemWnd::CUISocNewsItemWnd() : CUIWindow("CUISocNewsItemWnd") {}

CUISocNewsItemWnd::~CUISocNewsItemWnd() {}

void CUISocNewsItemWnd::Init(CUIXml& uiXml, LPCSTR start_from)
{
    CUIXmlInit xml_init;

    string512 str;

    xr_strcpy(str, start_from);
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

    strconcat(sizeof(str), str, start_from, ":date_text_cont");
    m_UITextDate = xr_new<CUIStatic>("Static");
    m_UITextDate->SetAutoDelete(true);
    xml_init.InitStatic(uiXml, str, 0, m_UITextDate);
    AttachChild(m_UITextDate);

    strconcat(sizeof(str), str, start_from, ":auto");
    xml_init.InitAutoStaticGroup(uiXml, str, 0, this);
}

void CUISocNewsItemWnd::Setup(GAME_NEWS_DATA& news_data)
{
    // Цветной префикс реплик (у ПК-оригинала имя и текст одного цвета, белого) отбрасываем.
    xr_string body = news_data.news_text.c_str();
    if (body.compare(0, 3, "%c[") == 0)
    {
        const size_t close = body.find(']');
        if (close != xr_string::npos && body.compare(3, 7, "default") != 0)
            body.erase(0, close + 1);
    }
    const bool legacy_news = news_data.m_type == GAME_NEWS_DATA::eTalk && body.empty();
    // Реплика разговора -- «Имя >> текст», как в оригинале.
    if (news_data.m_type == GAME_NEWS_DATA::eTalk && news_data.news_caption.size() && !legacy_news)
    {
        xr_string full = StringTable().translate(news_data.news_caption).c_str();
        full += " >> ";
        full += body;
        m_UIText->SetText(full.c_str());
    }
    else if (legacy_news)
        m_UIText->SetText(news_data.news_caption.c_str());
    else
        m_UIText->SetTextST(body.c_str());
    m_UIText->AdjustHeightToText();
    float h1 = m_UIText->GetWndPos().y + m_UIText->GetHeight();

    string128 _time;
    u32 years, months, days, hours, minutes, seconds, milliseconds;
    split_time(news_data.receive_time, years, months, days, hours, minutes, seconds, milliseconds);
    xr_sprintf(_time, "%02i/%02i/%04i %02i:%02i", days, months, years, hours, minutes);

    m_UITextDate->SetText(_time);
    m_UITextDate->AdjustHeightToText();
    float h2 = m_UITextDate->GetWndPos().y + m_UITextDate->GetHeight();

    m_UIImage->InitTexture(news_data.texture_name.c_str());
    // Значок из общей текстуры без сохранённого прямоугольника (старые сохранения): целиком атлас рисовать нельзя.
    const bool atlas_no_rect = legacy_news && !(news_data.tex_rect.x2 > 0.0f && news_data.tex_rect.y2 > 0.0f);
    m_UIImage->Show(!atlas_no_rect);
    if (news_data.tex_rect.x2 > 0.0f && news_data.tex_rect.y2 > 0.0f)
    {
        const Frect& tr = news_data.tex_rect;
        m_UIImage->GetUIStaticItem().SetTextureRect(Frect().set(tr.x1, tr.y1, tr.x1 + tr.x2, tr.y1 + tr.y2));
        m_UIImage->SetStretchTexture(true);
    }
    float h3 = m_UIImage->GetWndPos().y + m_UIImage->GetHeight();
    h1 = _max(h1, h2);
    h1 = _max(h1, h3);
    SetHeight(h1);
}
