#pragma once
#include "ui/UIDialogWnd.h"
#include "xrUICore/ListWnd/UIListItem.h"
#include "xrUICore/Callbacks/UIWndCallback.h"

class CGameTask;
class CUIStatic;
class CUIButton;
class SGameTaskObjective;
class CUISocEventsWnd;
class CUIEditBoxEx;
class CUIEditBox;

class CUISocTaskItem : public CUIListItem, public CUIWndCallback
{
    typedef CUIListItem inherited;

protected:
    CGameTask* m_GameTask;
    u16 m_TaskObjectiveIdx;
    void OnItemClicked(CUIWindow*, void*);
    void Init();

public:
    CUISocTaskItem(CUISocEventsWnd* w);
    virtual ~CUISocTaskItem();
    virtual void SendMessage(CUIWindow* pWnd, s16 msg, void* pData = NULL);

    virtual void SetGameTask(CGameTask* gt, u16 obj_idx);
#if defined(XR_PLATFORM_ANDROID)
    bool OnMouseAction(float x, float y, EUIMessages mouse_action) override;
#endif

    CGameTask* GameTask() { return m_GameTask; }
    u16 ObjectiveIdx() { return m_TaskObjectiveIdx; }
    SGameTaskObjective* Objective();

    CUISocEventsWnd* m_EventsWnd;
};

class CUISocTaskRootItem : public CUISocTaskItem
{
    typedef CUISocTaskItem inherited;

protected:
    CUIStatic* m_taskImage;
    CUIStatic* m_captionStatic;
    CUIStatic* m_captionTime;
    CUIStatic* m_remTimeStatic;
    CUI3tButton* m_switchDescriptionBtn;
    bool m_curr_descr_mode;
    void Init();

public:
    CUISocTaskRootItem(CUISocEventsWnd* w);
    virtual ~CUISocTaskRootItem();
    virtual void Update();
    virtual void SetGameTask(CGameTask* gt, u16 obj_idx);
    void OnSwitchDescriptionClicked(CUIWindow*, void*);

    virtual void MarkSelected(bool b);
    virtual bool OnDbClick();
};

class CUISocTaskSubItem : public CUISocTaskItem
{
    typedef CUISocTaskItem inherited;
    u32 m_active_color;
    u32 m_failed_color;
    u32 m_accomplished_color;
    u32 m_skiped_color;

protected:
    CUIStatic* m_ActiveObjectiveStatic;
    CUI3tButton* m_showDescriptionBtn;
    CUIStatic* m_descriptionStatic;
    CUIStatic* m_stateStatic;

    void Init();

public:
    CUISocTaskSubItem(CUISocEventsWnd* w);
    virtual ~CUISocTaskSubItem();
    virtual void Update();
    virtual void SetGameTask(CGameTask* gt, u16 obj_idx);
    void OnActiveObjectiveClicked();
    void OnShowDescriptionClicked(CUIWindow*, void*);
    virtual void MarkSelected(bool b);
    virtual bool OnDbClick();
};
/*
class CUISocUserTaskEditWnd;
class CUISocUserTaskItem :public CUISocTaskItem
{
    typedef			CUISocTaskItem	inherited;
protected:
    CUI3tButton*	m_showPointerBtn;
    CUI3tButton*	m_showLocationBtn;
    CUI3tButton*	m_editTextBtn;
    CUI3tButton*	m_removeBtn;
    CUIStatic*		m_captionStatic;
    CUIStatic*		m_descriptionStatic;
    CUIStatic*		m_image;
    CUISocUserTaskEditWnd* m_edtWnd;
    void			Init					();

public:
                    CUISocUserTaskItem			(CUISocEventsWnd* w);
    virtual			~CUISocUserTaskItem			();
    virtual void	Update					();
    virtual void	SetGameTask				(CGameTask* gt, u16 obj_idx);
            void	OnShowLocationClicked	();
            void	OnShowPointerClicked	();
            void	OnDescriptionChanged	();
            void	OnEditTextClicked		();
            void	OnRemoveClicked			();

    virtual bool	OnDbClick				()	{return true;};
    virtual void	MarkSelected			(bool b);
};

class CUISocUserTaskEditWnd : public CUIDialogWnd, public CUIWndCallback
{
    CUISocUserTaskItem*		m_userTask;
    CUI3tButton*			m_btnOk;
    CUI3tButton*			m_btnCancel;
    CUIFrameWindow*			m_background;

    CUIEditBox*			m_editCaption;
    CUIEditBoxEx*			m_editDescription;
protected:
            void			OnOk					();
            void			OnCancel				();
            void			Init					();
public:
                            CUISocUserTaskEditWnd		(CUISocUserTaskItem* itm);
    virtual void			SendMessage				(CUIWindow* pWnd, s16 msg, void* pData = NULL);
            void			Start					();
};*/