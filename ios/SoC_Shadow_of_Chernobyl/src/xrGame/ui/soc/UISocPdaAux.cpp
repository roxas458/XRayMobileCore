//=============================================================================
//  Filename:   UIPdaAux.cpp
//	Created by Roman E. Marchenko, vortex@gsc-game.kiev.ua
//	Copyright 2004. GSC Game World
//	---------------------------------------------------------------------------
//  Некоторые определения которые общие для всех диалогов ПДА
//=============================================================================

#include "StdAfx.h"
#include "UISocPdaAux.h"
#include "xrUICore/TabControl/UITabControl.h"
#include "xrUICore/TabControl/UITabButton.h"
#include "xrUICore/Static/UIStatic.h"

//////////////////////////////////////////////////////////////////////////

// const char * const ALL_PDA_HEADER_PREFIX	= "#root 15/FD-665#68";
const char* const ALL_PDA_HEADER_PREFIX = "# ";

void RearrangeTabButtons(CUITabControl* pTab, xr_vector<Fvector2>& vec_sign_places)
{
    TABS_VECTOR* btn_vec = pTab->GetButtonsVector();
    vec_sign_places.clear();
    if (btn_vec->empty()) // вкладка без кнопок (повреждённый xml): расставлять нечего
        return;
    vec_sign_places.resize(btn_vec->size());

    Fvector2 pos;
    pos.set((*btn_vec->begin())->GetWndPos());
    Fvector2 sign_sz;
    sign_sz.set(9.0f + 3.0f, 11.0f);
    u32 idx = 0;

    for (auto it = btn_vec->begin(); it != btn_vec->end(); ++it, ++idx)
    {
        if (idx != 0)
        {
            auto* st = xr_new<CUIStatic>("Separator");
            st->SetAutoDelete(true);
            pTab->AttachChild(st);
            st->SetFont((*it)->GetFont());
            st->SetTextColor(color_rgba(90, 90, 90, 255));
            st->SetText("//");
            st->SetWndSize((*it)->GetWndSize());
            st->AdjustWidthToText();
            st->SetWndPos(pos);
            pos.x += st->GetWndSize().x;
        }

        vec_sign_places[idx].set(pos);
        vec_sign_places[idx].y += iFloor(((*it)->GetWndSize().y - sign_sz.y) / 2.0f);
        vec_sign_places[idx].y = static_cast<float>(iFloor(vec_sign_places[idx].y));
        pos.x += sign_sz.x;

        (*it)->SetWndPos(pos);
        (*it)->AdjustWidthToText();
        pos.x += (*it)->GetWndSize().x + 3.0f;
    }
}


void draw_sign(CUIStatic* s, Fvector2& pos)
{
    s->SetWndPos(pos);
    s->Draw();
}
