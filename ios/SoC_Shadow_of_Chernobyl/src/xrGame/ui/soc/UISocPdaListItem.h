//////////////////////////////////////////////////////////////////////
// UIPdaListItem.h: элемент окна списка в PDA
// для отображения информации о контакте PDA
//////////////////////////////////////////////////////////////////////

#pragma once
#include "xrUICore/Windows/UIWindow.h"

class CUIFrameWindow;
class CUICharacterInfo;
class CInventoryOwner;

class CUISocPdaListItem : public CUIWindow
{
private:
    typedef CUIWindow inherited;

public:
    CUISocPdaListItem();
    virtual ~CUISocPdaListItem();
    virtual void Init(float x, float y, float width, float height);
    virtual void InitCharacter(CInventoryOwner* pInvOwner);

    void* m_data{};

protected:
    //информация о персонаже
    CUIFrameWindow* UIMask;
    CUICharacterInfo* UIInfo;
};