///////////////////////////////////////////////////////////////
// game_news.cpp
// реестр новостей: новости симуляции + сюжетные
///////////////////////////////////////////////////////////////

#include "StdAfx.h"
#include "game_news.h"
#include "Common/object_broker.h"

#include "ai_space.h"
#include "alife_simulator.h"
#include "alife_object_registry.h"
#include "xrAICore/Navigation/game_graph.h"

#include "date_time.h"
#include "xrServer_Objects_ALife_Monsters.h"

#include "specific_character.h"
#include "legacy_save.h"

// Тень Чернобыля: порядок и состав полей записи -- как у оригинала (прямоугольник значка там не сохраняется), чтобы
// сохранения оригинала загружались, а наши читались им. Прямоугольник значка едет в конце имени текстуры после
// метки 0x01 («имя\x01x y w h»); у записей оригинала метки нет, и прямоугольник остаётся пустым.
static constexpr char TEX_RECT_MARK = '\x01';

void GAME_NEWS_DATA::save(IWriter& stream)
{
    save_data(m_type, stream);
    save_data(news_caption, stream);
    save_data(news_text, stream);
    save_data(receive_time, stream);
    if (ShadowOfChernobylMode && tex_rect.x2 > 0.0f && tex_rect.y2 > 0.0f)
    {
        string512 packed;
        xr_sprintf(packed, "%s%c%g %g %g %g", texture_name.c_str() ? texture_name.c_str() : "", TEX_RECT_MARK,
            tex_rect.x1, tex_rect.y1, tex_rect.x2, tex_rect.y2);
        shared_str packed_name = packed;
        save_data(packed_name, stream);
    }
    else
        save_data(texture_name, stream);
}

// Сохранения, сделанные ранними сборками порта, хранят прямоугольник значка отдельными четырьмя числами после
// имени текстуры. Формат определяется по всему списку новостей один раз -- при чтении его первой записи:
// пробный разбор без чтения по настоящему (границы проверяются), «как у оригинала» предпочтителен.
namespace
{
bool parse_cstr(const u8*& p, const u8* end, bool allow_mark)
{
    for (size_t n = 0; p < end; ++p, ++n)
    {
        const u8 c = *p;
        if (c == 0)
        {
            ++p;
            return true;
        }
        if (n > 4096 || (c < 0x20 && c != '\n' && c != '\r' && c != '\t' && !(allow_mark && c == u8(TEX_RECT_MARK))))
            return false;
    }
    return false;
}

bool news_list_parses(const u8* p, const u8* end, u32 count, bool with_rect)
{
    for (u32 i = 0; i < count; ++i)
    {
        if (end - p < 4)
            return false;
        u32 type;
        memcpy(&type, p, 4);
        p += 4;
        if (type > 2)
            return false;
        if (!parse_cstr(p, end, false) || !parse_cstr(p, end, false))
            return false;
        if (end - p < 8)
            return false;
        p += 8;
        if (!parse_cstr(p, end, true))
            return false;
        if (with_rect)
        {
            if (end - p < 16)
                return false;
            float r[4];
            memcpy(r, p, 16);
            p += 16;
            for (float f : r)
                if (!std::isfinite(f) || f < 0.0f || f > 16384.0f)
                    return false;
        }
    }
    return true;
}
} // namespace

void GAME_NEWS_DATA::load(IReader& stream)
{
    // Розничная ТЧ: тип, текст, время, текстура и её прямоугольник, без заголовка.
    if (legacy_save::soc_registries())
    {
        load_data(m_type, stream);
        news_caption = shared_str();
        load_data(news_text, stream);
        load_data(receive_time, stream);
        load_data(texture_name, stream);
        stream.r(&tex_rect, sizeof(tex_rect));
        return;
    }

    static const void* s_next = nullptr;
    static bool s_legacy = false;
    if (ShadowOfChernobylMode && stream.pointer() != s_next)
    {
        // Первая запись списка: четыре байта до неё -- число записей.
        s_legacy = false;
        if (stream.tell() >= 4)
        {
            const u8* cur = static_cast<const u8*>(stream.pointer());
            const u8* end = cur + stream.elapsed();
            u32 count;
            memcpy(&count, cur - 4, 4);
            s_legacy = !news_list_parses(cur, end, count, false) && news_list_parses(cur, end, count, true);
        }
    }

    load_data(m_type, stream);
    load_data(news_caption, stream);
    load_data(news_text, stream);
    load_data(receive_time, stream);
    load_data(texture_name, stream);
    tex_rect = {};
    Frect legacy_rect{};
    if (ShadowOfChernobylMode && s_legacy)
        stream.r(&legacy_rect, sizeof(legacy_rect));
    if (ShadowOfChernobylMode && texture_name.size())
    {
        string512 packed;
        if (xr_strlen(texture_name.c_str()) >= sizeof(packed))
            return;
        xr_strcpy(packed, texture_name.c_str());
        if (char* mark = strchr(packed, TEX_RECT_MARK))
        {
            *mark = 0;
            float x1, y1, x2, y2;
            if (4 == sscanf(mark + 1, "%f %f %f %f", &x1, &y1, &x2, &y2))
                tex_rect.set(x1, y1, x2, y2);
            texture_name = packed;
        }
    }
    if (ShadowOfChernobylMode)
    {
        if (s_legacy && legacy_rect.x2 > 0.0f && legacy_rect.y2 > 0.0f)
            tex_rect = legacy_rect;
        s_next = stream.pointer();
    }
}
/*
LPCSTR GAME_NEWS_DATA::SingleLineText()
{
    if( xr_strlen(full_news_text.c_str()) )
        return full_news_text.c_str();
    string128	time = "";

    // Calc current time
    u32 years, months, days, hours, minutes, seconds, milliseconds;
    split_time		(receive_time, years, months, days, hours, minutes, seconds, milliseconds);
//#pragma todo("Satan->Satan : insert carry-over")
    //xr_sprintf(time, "%02i:%02i \\n", hours, minutes);
    xr_sprintf		(time, "%02i:%02i, ", hours, minutes);
//	strconcat	(result, locationName, time, newsPhrase);

    full_news_text			= time;
//	full_news_text			+= "%c[255,189,189,224] ";
    full_news_text			+= news_caption.c_str();
    full_news_text			+= " ";
//	full_news_text			+= " %c[default]";
    full_news_text			+= news_text.c_str();

    return full_news_text.c_str();
}
*/
