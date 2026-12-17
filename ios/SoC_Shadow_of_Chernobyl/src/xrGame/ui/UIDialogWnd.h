#pragma once

#include "xrUICore/Windows/UIWindow.h"

#include "UIDialogHolder.h"

class CUIDialogWnd : public CUIWindow
{
private:
    typedef CUIWindow inherited;
    CDialogHolder* m_pParentHolder;
    int m_aspect43{ -1 };           // -1 -- ещё не решено
    bool m_auto_aspect43{};
    unsigned m_xml_fallback_at_ctor{};

protected:
public:
    bool m_bWorkInPause;
    CUIDialogWnd(pcstr window_name);

    void Draw() override;
    // Сжатие экрана 4:3 на всё время рисования окна, включая то, что окно дорисовывает после Draw().
    bool BeginAspect43();
    void EndAspect43(bool began);
    // Тень Чернобыля: экран нарисован под 4:3 -- на широком экране его сжимают по горизонтали (см. Draw).
    void SetAspect43(bool on) { m_aspect43 = on ? 1 : 0; }
    void SetAutoAspect43() { m_auto_aspect43 = true; }
    // Во сколько раз сжимается по горизонтали экран 4:3 на широком экране. Не больше, чем на планшете 16:10:
    // на 21:9 честное сжатие оставляло окнам две трети ширины, и интерфейс выглядел вдвое мельче, чем в ЧН.
    static float Aspect43Kx();
    virtual ~CUIDialogWnd();

    virtual void Show(bool status);

    bool OnKeyboardAction(int dik, EUIMessages keyboard_action) override;
    bool OnControllerAction(int axis, const ControllerAxisState& state, EUIMessages controller_action) override;

    CDialogHolder* GetHolder() const { return m_pParentHolder; }
    void SetHolder(CDialogHolder* h) { m_pParentHolder = h; }

    virtual bool StopAnyMove() { return true; }
    virtual bool NeedCursor() const { return true; }
    virtual bool NeedCenterCursor() const { return true; }
    virtual bool WorkInPause() const { return m_bWorkInPause; }
    virtual bool Dispatch(int cmd, int param) { return true; }
    virtual void ShowOrHideDialog(bool bDoHideIndicators);
    virtual void ShowDialog(bool bDoHideIndicators);
    virtual void HideDialog();

    virtual bool IR_process();

    pcstr GetDebugType() override { return "CUIDialogWnd"; }
    void FillDebugInfo() override;

private:
    DECLARE_SCRIPT_REGISTER_FUNCTION(CUIWindow, CDialogHolder);
};
