// Oblivion Lost Remake: game_object methods that the mod's own engine adds.
//
// Collected from the mod's scripts (gamedata/scripts/*.script) and its engine API listing
// (scripts/lua_help.script): inventory moves, ammo boxes, outdoors test, torch / lamp helpers,
// actor input injection, shape radius, visual user data.

#include "pch_script.h"

#include "script_game_object.h"
#include "script_game_object_impl.h"
#include "Actor.h"
#include "ActorCondition.h"
#include "Inventory.h"
#include "InventoryOwner.h"
#include "inventory_item.h"
#include "WeaponAmmo.h"
#include "Torch.h"
#include "Car.h"
#include "Grenade.h"
#include "medkit.h"
#include "FoodItem.h"
#include "BottleItem.h"
#include "eatable_item.h"
#include "HangingLamp.h"
#include "Level.h"
#include "script_ini_file.h"
#include "InventoryBox.h"
#include "UIGameCustom.h"
#include "UIGameSP.h"
#include "ui/UITalkWnd.h"
#include "xrServerEntities/inventory_space.h"
#include "xrEngine/xr_object.h"
#include "xrEngine/xr_collide_form.h"
#include "Include/xrRender/Kinematics.h"
#include "Include/xrRender/RenderVisual.h"

#include <bitset>

// Actions blocked from scripts (checked by CActor::IR_OnKeyboard* on Android builds).
std::bitset<1024> g_olr_blocked_actions;

extern float olr_xvar_get(const char* key, float def);
extern void olr_xvar_set(const char* key, float v);

namespace
{
CInventoryOwner* owner_of(CScriptGameObject* self)
{
    return smart_cast<CInventoryOwner*>(&self->object());
}

CInventoryItem* item_of(CScriptGameObject* obj)
{
    return obj ? smart_cast<CInventoryItem*>(&obj->object()) : nullptr;
}

CActor* actor_of(CScriptGameObject* self)
{
    return smart_cast<CActor*>(&self->object());
}

bool move_to(CScriptGameObject* self, CScriptGameObject* item, int where)
{
    CInventoryOwner* owner = owner_of(self);
    CInventoryItem* it = item_of(item);
    if (!owner || !it)
        return false;
    CInventory& inv = owner->inventory();
    switch (where)
    {
    case 0: return inv.Ruck(it);
    case 1:
    {
        const u16 slot = it->BaseSlot();
        if (slot == NO_ACTIVE_SLOT)
            return false;
        return inv.Slot(slot, it);
    }
    default: return inv.Belt(it);
    }
}

u32 ruck_count(CScriptGameObject* self)
{
    CInventoryOwner* owner = owner_of(self);
    return owner ? u32(owner->inventory().m_ruck.size()) : 0u;
}

bool is_in_slot(CScriptGameObject* self, CScriptGameObject* item)
{
    CInventoryOwner* owner = owner_of(self);
    CInventoryItem* it = item_of(item);
    return owner && it && owner->inventory().InSlot(it);
}

bool is_in_ruck(CScriptGameObject* self, CScriptGameObject* item)
{
    CInventoryOwner* owner = owner_of(self);
    CInventoryItem* it = item_of(item);
    return owner && it && owner->inventory().InRuck(it);
}

void invalidate_inventory(CScriptGameObject* self)
{
    if (CInventoryOwner* owner = owner_of(self))
        owner->inventory().InvalidateState();
}

void set_cost(CScriptGameObject* self, u32 cost)
{
    if (CInventoryItem* it = smart_cast<CInventoryItem*>(&self->object()))
        it->SetCost(cost);
}

void set_item_name(CScriptGameObject* self, pcstr name)
{
    if (CInventoryItem* it = smart_cast<CInventoryItem*>(&self->object()))
        it->SetItemName(name);
}

void set_item_description(CScriptGameObject* self, pcstr text)
{
    if (CInventoryItem* it = smart_cast<CInventoryItem*>(&self->object()))
        it->SetItemDescription(text);
}

CWeaponAmmo* ammo_of(CScriptGameObject* self) { return smart_cast<CWeaponAmmo*>(&self->object()); }

u32 get_ammo_box_curr(CScriptGameObject* self)
{
    CWeaponAmmo* a = ammo_of(self);
    return a ? a->m_boxCurr : 0u;
}

u32 get_ammo_box_size(CScriptGameObject* self)
{
    CWeaponAmmo* a = ammo_of(self);
    return a ? a->m_boxSize : 0u;
}

void set_ammo_box_curr(CScriptGameObject* self, u32 v)
{
    if (CWeaponAmmo* a = ammo_of(self))
        a->m_boxCurr = u16(std::min<u32>(v, a->m_boxSize));
}

bool outdoors_at(const Fvector& pos)
{
    Fvector start = pos;
    start.y += 1.0f;
    const Fvector dir{0.f, 1.f, 0.f};
    collide::rq_result R;
    return !Level().ObjectSpace.RayPick(start, dir, 120.f, collide::rqtStatic, R, nullptr);
}

bool is_actor_outdoors(CScriptGameObject* self) { return outdoors_at(self->object().Position()); }

CTorch* get_torch(CScriptGameObject* self)
{
    if (CTorch* own = smart_cast<CTorch*>(&self->object()))
        return own;
    CInventoryOwner* owner = owner_of(self);
    if (!owner)
        return nullptr;
    PIItem it = owner->inventory().ItemFromSlot(TORCH_SLOT);
    return it ? smart_cast<CTorch*>(it) : nullptr;
}

void action_press(CScriptGameObject* self, int cmd)
{
    if (CActor* a = actor_of(self))
        a->IR_OnKeyboardPress(cmd);
}

void action_release(CScriptGameObject* self, int cmd)
{
    if (CActor* a = actor_of(self))
        a->IR_OnKeyboardRelease(cmd);
}

void action_hold(CScriptGameObject* self, int cmd)
{
    if (CActor* a = actor_of(self))
        a->IR_OnKeyboardHold(cmd);
}

void action_block(CScriptGameObject*, int cmd)
{
    if (cmd >= 0 && cmd < int(g_olr_blocked_actions.size()))
        g_olr_blocked_actions.set(size_t(cmd));
}

void action_unblock(CScriptGameObject*, int cmd)
{
    if (cmd >= 0 && cmd < int(g_olr_blocked_actions.size()))
        g_olr_blocked_actions.reset(size_t(cmd));
}

float get_shape_radius(CScriptGameObject* self)
{
    CCF_Shape* shape = smart_cast<CCF_Shape*>(self->object().GetCForm());
    if (!shape)
        return self->object().Radius();
    float r = 0.f;
    for (const auto& s : shape->Shapes())
    {
        if (s.type == 0)
            r = std::max(r, s.data.sphere.R);
        else
        {
            const Fvector ext = {s.data.box.i.magnitude(), s.data.box.j.magnitude(), s.data.box.k.magnitude()};
            r = std::max(r, std::max(ext.x, std::max(ext.y, ext.z)));
        }
    }
    return r;
}

CScriptIniFile* get_visual_ini(CScriptGameObject* self)
{
    IRenderVisual* vis = self->object().Visual();
    IKinematics* k = vis ? vis->dcast_PKinematics() : nullptr;
    return k ? reinterpret_cast<CScriptIniFile*>(k->LL_UserData()) : nullptr;
}

float get_alcohol(CScriptGameObject* self)
{
    CActor* a = actor_of(self);
    return a ? a->conditions().GetAlcohol() : 0.f;
}

void set_alcohol(CScriptGameObject* self, float v)
{
    if (CActor* a = actor_of(self))
        a->conditions().ChangeAlcohol(v - a->conditions().GetAlcohol());
}


float get_actor_thirst(CScriptGameObject*) { return olr_xvar_get("_engine_thirst", 1.f); }
float get_actor_sleep(CScriptGameObject*) { return olr_xvar_get("_engine_sleep", 1.f); }

// the mod passes deltas (set_actor_sleep(-0.35), set_actor_thirst(1)); the engine keeps the level in [0, 1]
void set_actor_thirst(CScriptGameObject*, float d)
{
    olr_xvar_set("_engine_thirst", std::min(1.f, std::max(0.f, olr_xvar_get("_engine_thirst", 1.f) + d)));
}

void set_actor_sleep(CScriptGameObject*, float d)
{
    olr_xvar_set("_engine_sleep", std::min(1.f, std::max(0.f, olr_xvar_get("_engine_sleep", 1.f) + d)));
}

// actor.state.walk / run / sprint / stand / crouch / jump ... (movement flags of the actor)
struct OlrActorState
{
    u32 s;
};

OlrActorState get_actor_state(CScriptGameObject* self)
{
    CActor* a = actor_of(self);
    return OlrActorState{a ? a->MovingState() : 0u};
}

bool st_moving(const OlrActorState* st) { return (st->s & mcAnyMove) != 0; }

// ---- 17.11: API движка мода, которое его скрипты вызывают, а порт не давал (найдено по журналу и сверкой с lua_help.script) ----

// level.get_second_talker(): с кем сейчас говорит игрок (nick.script, olr_ai_trade.script); nil, если диалога нет.
CScriptGameObject* get_second_talker()
{
    CUIGameSP* ui = smart_cast<CUIGameSP*>(CurrentGameUI());
    if (!ui || !ui->TalkMenu || !ui->TalkMenu->IsShown())
        return nullptr;
    CInventoryOwner* other = ui->TalkMenu->OthersInvOwner();
    CGameObject* go = other ? smart_cast<CGameObject*>(other) : nullptr;
    return go ? go->lua_game_object() : nullptr;
}

// Ящик (в том числе багажник машины): сколько в нём предметов и предмет по номеру (bind_car.script).
u32 inv_box_count(CScriptGameObject* self)
{
    CInventoryBox* box = smart_cast<CInventoryBox*>(&self->object());
    return box ? u32(box->m_items.size()) : 0u;
}

CScriptGameObject* object_from_inv_box(CScriptGameObject* self, u32 index)
{
    CInventoryBox* box = smart_cast<CInventoryBox*>(&self->object());
    if (!box || index >= box->m_items.size())
        return nullptr;
    CGameObject* go = smart_cast<CGameObject*>(Level().Objects.net_Find(box->m_items[index]));
    return go ? go->lua_game_object() : nullptr;
}

// Интерфейс объекта для скриптов мода: get_interface():Visual() -- модель, по ней ищут кость цели.
CGameObject* get_interface(CScriptGameObject* self) { return &self->object(); }

// Владелец инвентаря (у актёра и NPC); у остальных объектов nil. Отдельного скриптового класса нет: возвращаем сам game_object,
// у него есть SetName (мод переименовывает героя: get_inventory_owner():SetName("Стрелок")).
CScriptGameObject* get_inventory_owner(CScriptGameObject* self)
{
    return smart_cast<CInventoryOwner*>(&self->object()) ? self : nullptr;
}

void inventory_owner_set_name(CScriptGameObject* self, pcstr name)
{
    if (CInventoryOwner* io = smart_cast<CInventoryOwner*>(&self->object()); io && name)
        io->SetGameName(name);
}

// Переместить онлайн-объект (багажник едет вместе с машиной).
void set_object_position(CScriptGameObject* self, Fvector pos) { self->object().MoveTo(pos); }

// Повернуть онлайн-объект лицом по направлению (второй аргумент мода -- время поворота, здесь мгновенно).
void set_object_direction(CScriptGameObject* self, Fvector dir, float)
{
    if (dir.square_magnitude() < EPS)
        return;
    dir.normalize();
    float h = 0.f, p = 0.f;
    dir.getHP(h, p);
    Fmatrix& m = self->object().XFORM();
    const Fvector c = m.c;
    m.setHPB(h, 0.f, 0.f);
    m.c = c;
}

// Название предмета для подсказок («Съесть ... (F)»): у предмета -- отображаемое имя, у остальных -- имя объекта.
pcstr get_object_name(CScriptGameObject* self)
{
    if (CInventoryItem* it = smart_cast<CInventoryItem*>(&self->object()))
        return it->NameItem();
    return self->object().cName().c_str();
}

// Ответ собеседника в окне диалога (nick.script: подсказка с портретом).
void add_answer_news(CScriptGameObject* self, pcstr /*who*/, pcstr text, pcstr icon, Frect rect)
{
    self->AddIconedTalkMessage(text, icon, rect, "simple_answer_item");
}

// Видит ли объект (игрок -- по камере, остальные -- по глазам) другой объект прямо сейчас: в поле зрения и без стены.
bool see_right_now(CScriptGameObject* self, CScriptGameObject* who)
{
    if (!who)
        return false;
    Fvector eye, forward;
    if (actor_of(self))
    {
        eye = Device.vCameraPosition;
        forward = Device.vCameraDirection;
    }
    else
    {
        eye = self->object().Position();
        eye.y += 1.6f;
        forward = self->object().Direction();
    }
    Fvector target = who->object().Position();
    target.y += 1.0f;
    Fvector d;
    d.sub(target, eye);
    const float dist = d.magnitude();
    if (dist < 0.3f)
        return true;
    if (dist > 150.f)
        return false;
    d.mul(1.f / dist);
    const float half = atanf(tanf(deg2rad(Device.fFOV) * 0.5f) * Device.fASPECT);
    if (d.dotproduct(forward) < cosf(half))
        return false;
    collide::rq_result R;
    return !Level().ObjectSpace.RayPick(eye, d, dist - 0.3f, collide::rqtStatic, R, nullptr);
}

// NPC шлёт сообщение в КПК (xr_sos.script): в порте отдельного окна нет -- вызов принимается без действия.
void send_pda_message(CScriptGameObject*, u32, CScriptGameObject*) {}
} // namespace

void olr_register_extra(lua_State* L)
{
    using namespace luabind;
    module(L, "level")
    [
        def("get_second_talker", &get_second_talker)
    ];
    module(L)
    [
        class_<OlrActorState>("olr_actor_state")
            .property("stand", +[](const OlrActorState* st) { return !st_moving(st) && !(st->s & (mcCrouch | mcJump)); })
            .property("walk", +[](const OlrActorState* st) { return st_moving(st) && (st->s & mcAccel) && !(st->s & mcSprint); })
            .property("run", +[](const OlrActorState* st) { return st_moving(st) && !(st->s & (mcAccel | mcSprint)); })
            .property("sprint", +[](const OlrActorState* st) { return (st->s & mcSprint) != 0; })
            .property("crouch", +[](const OlrActorState* st) { return (st->s & mcCrouch) != 0; })
            .property("jump", +[](const OlrActorState* st) { return (st->s & mcJump) != 0; })
            .property("moving", +[](const OlrActorState* st) { return st_moving(st); })
    ];
}


luabind::class_<CScriptGameObject>& script_register_game_object_olr(luabind::class_<CScriptGameObject>& instance)
{
    using namespace luabind;

    instance
        .def("move_to_ruck", +[](CScriptGameObject* s, CScriptGameObject* i) { return move_to(s, i, 0); })
        .def("move_to_slot", +[](CScriptGameObject* s, CScriptGameObject* i) { return move_to(s, i, 1); })
        .def("move_to_slot", +[](CScriptGameObject* s, CScriptGameObject* i, bool) { return move_to(s, i, 1); })
        .def("move_to_belt", +[](CScriptGameObject* s, CScriptGameObject* i) { return move_to(s, i, 2); })
        .def("is_car", +[](CScriptGameObject* s) { return smart_cast<CCar*>(&s->object()) != nullptr; })
        .def("is_grenade", +[](CScriptGameObject* s) { return smart_cast<CGrenade*>(&s->object()) != nullptr; })
        .def("is_medkit", +[](CScriptGameObject* s) { return smart_cast<CMedkit*>(&s->object()) != nullptr; })
        .def("is_eatable_item", +[](CScriptGameObject* s) { return smart_cast<CEatableItem*>(&s->object()) != nullptr; })
        .def("is_food_item", +[](CScriptGameObject* s) { return smart_cast<CFoodItem*>(&s->object()) != nullptr; })
        .def("is_bottle_item", +[](CScriptGameObject* s) { return smart_cast<CBottleItem*>(&s->object()) != nullptr; })
        .def("is_obj_outdoors", +[](CScriptGameObject* s) { return outdoors_at(s->object().Position()); })
        .def("ruck_count", &ruck_count)
        .def("is_in_slot", &is_in_slot)
        .def("is_in_ruck", &is_in_ruck)
        .def("invalidate_inventory", &invalidate_inventory)
        .def("set_cost", &set_cost)
        .def("set_name", &set_item_name)
        .def("set_description", &set_item_description)
        .def("get_ammo_box_curr", &get_ammo_box_curr)
        .def("get_ammo_box_size", &get_ammo_box_size)
        .def("set_ammo_box_curr", &set_ammo_box_curr)
        .def("is_actor_outdoors", &is_actor_outdoors)
        .def("get_torch", &get_torch)
        .def("press_action", &action_press)
        .def("release_action", &action_release)
        .def("hold_action", &action_hold)
        .def("block_action", &action_block)
        .def("unblock_action", &action_unblock)
        .def("get_actor_thirst", &get_actor_thirst)
        .def("set_actor_thirst", &set_actor_thirst)
        .def("get_actor_sleep", &get_actor_sleep)
        .def("set_actor_sleep", &set_actor_sleep)
        .def("get_shape_radius", &get_shape_radius)
        .def("get_visual_ini", &get_visual_ini)
        .def("get_interface", &get_interface)
        .def("get_inventory_owner", &get_inventory_owner)
        .def("SetName", &inventory_owner_set_name)
        .def("inv_box_count", &inv_box_count)
        .def("object_from_inv_box", &object_from_inv_box)
        .def("set_position", &set_object_position)
        .def("set_direction", &set_object_direction)
        .def("get_name", &get_object_name)
        .def("add_answer_news", &add_answer_news)
        .def("see_right_now", &see_right_now)
        .def("send_pda_message", &send_pda_message)
        .property("alcohol", &get_alcohol, &set_alcohol)
        .property("state", &get_actor_state);
    return instance;
}

