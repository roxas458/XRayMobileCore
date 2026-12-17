#include "StdAfx.h"
#include "UIDialogWnd.h"
#include "xrUICore/ui_base.h"
#include "UIMMShniaga.h"
#if defined(XR_PLATFORM_ANDROID)
#include "xrEngine/touch_ui_xform.h"
#endif

CUIDialogWnd::CUIDialogWnd(pcstr window_name) : CUIWindow(window_name)
{
    m_pParentHolder = NULL;
    m_bWorkInPause = false;
    m_bShowMe = false;
    m_xml_fallback_at_ctor = g_ui_xml_fallback_count;
}

void CUIDialogWnd::Draw()
{
    const bool began = BeginAspect43();
    inherited::Draw();
    EndAspect43(began);
}

float CUIDialogWnd::Aspect43Kx()
{
    // (10 / 16) / (3 / 4): экран 16:10 -- планшет, на котором интерфейс подбирали.
    constexpr float MIN_KX = 0.8333f;
    return std::max(UI().get_current_kx(), MIN_KX);
}

bool CUIDialogWnd::BeginAspect43()
{
#if defined(XR_PLATFORM_ANDROID)
    if (ShadowOfChernobylMode && UI().is_widescreen())
    {
        if (m_aspect43 < 0)
        {
            // Скриптовое окно, для которого не нашлось xml в широком варианте (_16), нарисовано под 4:3.
            // Главное меню (там шниага) устроено иначе и так выглядит правильно.
            bool on = m_auto_aspect43 && g_ui_xml_fallback_count != m_xml_fallback_at_ctor;
            if (on)
            {
                for (const CUIWindow* child : GetChildWndList())
                {
                    if (dynamic_cast<const CUIMMShniaga*>(child))
                    {
                        on = false;
                        break;
                    }
                }
            }
            m_aspect43 = on ? 1 : 0;
        }
        if (m_aspect43 == 1 && !g_touch_ui_xform.on)
        {
            const float kx = Aspect43Kx();
            g_touch_ui_xform.ax = float(Device.dwWidth) * 0.5f;
            g_touch_ui_xform.ay = 0.f;
            g_touch_ui_xform.k = 1.f;
            g_touch_ui_xform.ty = 0.f;
            g_touch_ui_xform.alpha = 1.f;
            g_touch_ui_xform.kx = kx;
            g_touch_ui_xform.on = true;
            g_ui43_kx = kx;
            g_ui43_frame = Device.dwFrame;
            return true;
        }
    }
#endif
    return false;
}

void CUIDialogWnd::EndAspect43(bool began)
{
#if defined(XR_PLATFORM_ANDROID)
    if (began)
    {
        g_touch_ui_xform.on = false;
        g_touch_ui_xform.kx = 1.f;
    }
#else
    (void)began;
#endif
}

CUIDialogWnd::~CUIDialogWnd()
{
    // Окно скрипта мода удалил сборщик мусора Lua, пока оно числилось в списках держателя: TopInputReceiver()
    // возвращал уже освобождённый объект, вызов NeedCursor() шёл по чужой таблице (Tecno CK7n, Poco C65: вылет в
    // CDialogHolder::UpdateCursorVisibility при загрузке, 20.11).
    if (m_pParentHolder)
    {
        m_pParentHolder->OnDialogDestroyed(this);
        m_pParentHolder = nullptr;
    }
}
void CUIDialogWnd::Show(bool status)
{
#if defined(XR_PLATFORM_ANDROID)
    const bool was_shown = IsShown();
#endif
    inherited::Show(status);

    if (status)
    {
        ResetAll();
#if defined(XR_PLATFORM_ANDROID)
        // Окно прятали, пока палец ещё лежал (редактор раскладки прячет
        // главное меню; выход из него -- системной «Назад»): захват мыши
        // оставался у того, кого касались, и касания уходили только ему --
        // кнопки модов в меню не нажимались, пока не тронешь само меню.
        // Только при появлении: Show(true) зовут и у видимого окна, и сброс
        // посреди касания срывал обычный щелчок.
        if (!was_shown)
        {
            if (CUIWindow* capturer = GetMouseCapturer())
            {
                SetCapture(capturer, false);
            }
        }
#endif
    }
}

bool CUIDialogWnd::OnKeyboardAction(int dik, EUIMessages keyboard_action)
{
    if (!IR_process())
        return false;
    if (inherited::OnKeyboardAction(dik, keyboard_action))
        return true;
    return false;
}

bool CUIDialogWnd::OnControllerAction(int axis, const ControllerAxisState& state, EUIMessages controller_action)
{
    if (!IR_process())
        return false;
    if (inherited::OnControllerAction(axis, state, controller_action))
        return true;
    return false;
}

bool CUIDialogWnd::IR_process()
{
    if (!IsEnabled())
        return false;

    if (GetHolder() && GetHolder()->IgnorePause())
        return true;

    if (Device.Paused() && !WorkInPause())
        return false;

    return true;
}

void CUIDialogWnd::FillDebugInfo()
{
#ifndef MASTER_GOLD
    CUIWindow::FillDebugInfo();

    if (ImGui::CollapsingHeader(CUIDialogWnd::GetDebugType()))
    {
        ImGui::LabelText("Current holder", "%s", m_pParentHolder ? m_pParentHolder->GetDebugType() : "none");
        ImGui::LabelText("Work in pause", m_bWorkInPause ? "true" : "false");
    }
#endif
}

CDialogHolder* CurrentDialogHolder();

void CUIDialogWnd::ShowOrHideDialog(bool bDoHideIndicators)
{
    if (IsShown())
        GetHolder()->StopDialog(this);
    else
        CurrentDialogHolder()->StartDialog(this, bDoHideIndicators);
}

void CUIDialogWnd::ShowDialog(bool bDoHideIndicators)
{
    if (!IsShown())
        CurrentDialogHolder()->StartDialog(this, bDoHideIndicators);
}

void CUIDialogWnd::HideDialog()
{
    if (GetHolder() && IsShown())
        GetHolder()->StopDialog(this);
}
