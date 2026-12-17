#include "StdAfx.h"

#include "UISocPdaListItem.h"
#include "Actor.h"
#include "ui/UIInventoryUtilities.h"

#include "xrUICore/XML/xrUIXmlParser.h"
#include "ui/UIXmlInit.h"

#include "xrServerEntities/character_info.h"

#include "xrUICore/Windows/UIFrameWindow.h"
#include "InventoryOwner.h"
#include "ui/UICharacterInfo.h"
#include "xrUICore/Static/UIStatic.h"

#define PDA_CONTACT_CHAR "pda_character.xml"

CUISocPdaListItem::CUISocPdaListItem() : CUIWindow("CUISocPdaListItem")
{
    UIMask = NULL;
    UIInfo = NULL;
}

CUISocPdaListItem::~CUISocPdaListItem() {}

void CUISocPdaListItem::Init(float x, float y, float width, float height)
{
    SetWndRect(Frect().set(x, y, x + width, y + height));

    CUIXml uiXml;
    const bool xml_result = uiXml.Load(CONFIG_PATH, UI_PATH, UI_PATH_DEFAULT, PDA_CONTACT_CHAR);
    R_ASSERT2(xml_result, "xml file not found");

    UIInfo = xr_new<CUICharacterInfo>();
    UIInfo->SetAutoDelete(true);
    AttachChild(UIInfo);
    UIInfo->InitCharacterInfo(Fvector2().set(0, 0), Fvector2().set(width, height), PDA_CONTACT_CHAR);

    // Маска значка (mask_frame_window) в движке больше не поддерживается; значок рисуется без неё.
    CUIXmlInit::InitAutoStaticGroup(uiXml, "pda_char_auto_statics", 0, this);
}

void CUISocPdaListItem::InitCharacter(CInventoryOwner* pInvOwner)
{
    VERIFY(pInvOwner);
    UIInfo->InitCharacter(pInvOwner->object_id());
}
