#pragma once
#include "xrUICore/Windows/UIWindow.h"

class CUIFrameWindow;
class CUIFrameLineWnd;
class CUIAnimatedStatic;
class CUIStatic;
class CUICharacterInfo;
class CUIScrollView;
class CUIXml;
class CSE_ALifeTraderAbstract;

class CUISocStalkersRankingWnd : public CUIWindow
{
    typedef CUIWindow inherited;

public:
    CUISocStalkersRankingWnd() : CUIWindow("CUISocStalkersRankingWnd") {}
    void Init();
    virtual void Show(bool status);
    void ShowHumanDetails();

protected:
    CUIFrameWindow* UIInfoFrame{};
    CUIFrameWindow* UICharIconFrame{};
    CUIFrameLineWnd* UIInfoHeader{};
    CUIFrameLineWnd* UICharIconHeader{};
    CUIAnimatedStatic* UIAnimatedIcon{};
    // информация о персонаже
    CUIWindow* UICharacterWindow{};
    CUICharacterInfo* UICharacterInfo{};
    void FillList();
    CUIScrollView* UIList{};
    void AddStalkerItem(CUIXml* xml, int num, CSE_ALifeTraderAbstract* t);
    void AddActorItem(CUIXml* xml, int num, CSE_ALifeTraderAbstract* t);

public:
    CUIScrollView& GetTopList() { return *UIList; }
    void ShowHumanInfo(u16 id);
    virtual void Reset();
};

class CUISocStalkerRankingInfoItem : public CUIWindow, public CUISelectable
{
    CUISocStalkersRankingWnd* m_StalkersRankingWnd;
    u32 m_stored_alpha;

public:
    u16 m_humanID;
    CUIStatic* m_text1;
    CUIStatic* m_text2;
    CUIStatic* m_text3;

public:
    CUISocStalkerRankingInfoItem(CUISocStalkersRankingWnd*);

    void Init(CUIXml* xml, LPCSTR path, int idx);
    virtual void SetSelected(bool b);
    virtual bool OnMouseDown(int mouse_btn);
};

class CUISocStalkerRankingElipsisItem : public CUISocStalkerRankingInfoItem
{
    typedef CUISocStalkerRankingInfoItem inherited;

public:
    CUISocStalkerRankingElipsisItem(CUISocStalkersRankingWnd*);
    virtual void SetSelected(bool b);
    virtual bool OnMouseDown(int mouse_btn);
};
