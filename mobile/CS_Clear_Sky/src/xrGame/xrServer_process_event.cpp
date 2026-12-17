#include "StdAfx.h"
#include "xrServer.h"
#include "game_sv_single.h"
#include "alife_simulator.h"
#include "xrServer_Objects.h"
#include "game_base.h"
#include "game_cl_base.h"
#include "ai_space.h"
#include "alife_object_registry.h"
#include "xrServer_Objects_ALife_Items.h"
#include "xrServer_Objects_ALife_Monsters.h"
#include "xrNetServer/NET_Messages.h"
#include "Hit.h"
#include "xrServerEntities/xrMessages.h"

#if defined(XR_PLATFORM_ANDROID)
#include "Level.h"
#include "GameObject.h"

// Объект принадлежит клиенту: это его игрок или вещь в инвентаре его игрока (вещи числятся за клиентом
// сервера, поэтому идём по цепочке родителей).
static bool sv_belongs(xrServer* sv, xrClientData* from, CSE_Abstract* e)
{
    for (int depth = 0; e && depth < 16; ++depth)
    {
        if (e->owner == from)
            return true;
        if (e->ID_Parent == 0xffff)
            return false;
        e = sv->ID_to_entity(e->ID_Parent);
    }
    return false;
}

// Расстояние между объектами на сервере (по игровым объектам: у вещей на земле позиция -- из физики).
static bool sv_near(u16 a, u16 b, float max_distance)
{
    if (!g_pGameLevel)
        return true;
    IGameObject* oa = Level().Objects.net_Find(a);
    IGameObject* ob = Level().Objects.net_Find(b);
    if (!oa || !ob)
        return true; // объекта ещё нет у клиента сервера -- проверить нечем, решает дальнейшая логика
    const Fvector& pa = oa->Position();
    const Fvector& pb = ob->Position();
    return pa.distance_to(pb) <= max_distance;
}

// Подобрать с земли можно только вещь (не игрока, не аномалию) и только рядом с собой.
// 10 м -- радиус подбора с запасом на задержку сети; «пылесос» по всей карте отсекается.
static bool sv_may_take(xrServer* sv, CSE_Abstract* taker, u16 item_id)
{
    CSE_Abstract* item = sv->ID_to_entity(item_id);
    if (!item || !smart_cast<CSE_ALifeInventoryItem*>(item))
        return false;
    if (item->ID_Parent != 0xffff)
        return false;
    return sv_near(taker->ID, item_id, 10.f);
}

// Игровые события (GE_GAME_EVENT), которые шлёт клиент: меню, покупка, голосование, чат-фразы,
// готовность, смена имени. Остальные порождает сервер; неизвестный номер ронял сервер по R_ASSERT
// («Game Event not implemented»).
static bool sv_remote_game_event_allowed(xrClientData* from, NET_Packet& P)
{
    if (P.r_elapsed() < sizeof(u16))
        return false;
    const u32 at = P.r_tell();
    const u16 game_event = P.r_u16();
    bool allowed = false;
    switch (game_event)
    {
    case GAME_EVENT_PLAYER_READY:
    case GAME_EVENT_PLAYER_BUY_FINISHED:
    case GAME_EVENT_PLAYER_BUYMENU_OPEN:
    case GAME_EVENT_PLAYER_BUYMENU_CLOSE:
    case GAME_EVENT_PLAYER_BUY_SPAWN:
    case GAME_EVENT_PLAYER_GAME_MENU:
    case GAME_EVENT_VOTE_START:
    case GAME_EVENT_VOTE_YES:
    case GAME_EVENT_VOTE_NO:
    case GAME_EVENT_GET_ACTIVE_VOTE:
    case GAME_EVENT_PLAYER_NAME:
    case GAME_EVENT_SPEECH_MESSAGE:
    case GAME_EVENT_PLAYER_STARTED: allowed = true; break;
    case GAME_EVENT_PLAYER_KILL:
        // «Самоубийство» (g_kill): номер игрока -- из пакета, и любой мог убить любого.
        allowed = P.r_elapsed() >= sizeof(u16) && from->ps && P.r_u16() == from->ps->GameID;
        break;
    }
    P.r_seek(at);
    return allowed;
}

// События, которые удалённый клиент вправе прислать серверу: действия его собственного игрока и его вещей,
// попадания (проверяются отдельно) и игровые события из списка выше. Всё остальное -- деньги, перемещение,
// смерть, взрывы, аномалии, ограничения, видимость, статусы ящиков, улучшения -- порождает только сервер.
static bool sv_remote_event_allowed(xrServer* sv, xrClientData* from, u16 type, CSE_Abstract* receiver, NET_Packet& P)
{
    switch (type)
    {
    // Действия над своим игроком или вещью из своего инвентаря.
    case GE_INV_ACTION:
    case GEG_PLAYER_ACTIVATE_SLOT:
    case GEG_PLAYER_ITEM_EAT:
    case GEG_PLAYER_DISABLE_SPRINT:
    case GEG_PLAYER_WEAPON_HIDE_STATE:
    case GEG_PLAYER_ITEM2SLOT:
    case GEG_PLAYER_ITEM2BELT:
    case GEG_PLAYER_ITEM2RUCK:
    case GEG_PLAYER_ITEM_SELL:
    case GEG_PLAYER_ACTIVATEARTEFACT:
    case GEG_PLAYER_ATTACH_HOLDER:
    case GEG_PLAYER_DETACH_HOLDER:
    case GEG_PLAYER_USE_BOOSTER:
    case GE_ACTOR_JUMPING:
    case GE_INFO_TRANSFER:
    case GE_WPN_STATE_CHANGE:
    case GE_ADDON_ATTACH:
    case GE_ADDON_DETACH:
    case GE_OWNERSHIP_REJECT:
    case GE_TRADE_SELL:
    case GE_LAUNCH_ROCKET:
    case GE_DESTROY: return sv_belongs(sv, from, receiver);
    // Подбор: забирает свой игрок, вещь -- на земле и рядом.
    case GE_OWNERSHIP_TAKE:
    case GE_OWNERSHIP_TAKE_MP_FORCED:
    case GE_TRADE_BUY:
    {
        if (!receiver || receiver->owner != from || P.r_elapsed() < sizeof(u16))
            return false;
        const u32 at = P.r_tell();
        const u16 item_id = P.r_u16();
        P.r_seek(at);
        return sv_may_take(sv, receiver, item_id);
    }
    case GE_REQUEST_PLAYERS_INFO: return true;
    // Попадание присылает клиент стрелка: «кто попал» должен быть его же объект (или это урон самому
    // себе), сила -- конечное неотрицательное число в разумных пределах. Иначе игрок бил бы от чужого
    // имени, лечил бы и убивал мгновенно любого.
    case GE_HIT:
    case GE_HIT_STATISTIC:
    {
        if (P.r_elapsed() < 2 * sizeof(u16) + 2 * sizeof(float))
            return false;
        const u32 at = P.r_tell();
        SHit hit;
        hit.PACKET_TYPE = type;
        hit.Read_Packet_Cont(P);
        P.r_seek(at);
        if (!std::isfinite(hit.power) || hit.power < 0.f || hit.power > 5000.f || !std::isfinite(hit.impulse) ||
            hit.impulse < 0.f || hit.impulse > 50000.f || (hit.hit_type == ALife::eHitTypeFireWound && !std::isfinite(hit.armor_piercing)) ||
            u32(hit.hit_type) >= u32(ALife::eHitTypeMax) ||
            !_valid(hit.dir) || !_valid(hit.p_in_bone_space))
            return false;
        if (!receiver)
            return false;
        const bool self_hit = receiver->owner == from;
        if (hit.whoID == 0xffff)
            return self_hit;
        if (hit.whoID == receiver->ID)
            return self_hit;
        CSE_Abstract* who_entity = sv->ID_to_entity(hit.whoID);
        if (!who_entity || who_entity->owner != from)
            return false;
        // Оружие попадания -- своё (из инвентаря стрелка) или нет оружия.
        if (hit.weaponID != 0xffff && hit.weaponID != hit.whoID)
        {
            CSE_Abstract* weapon = sv->ID_to_entity(hit.weaponID);
            if (weapon && !sv_belongs(sv, from, weapon) && weapon->ID_Parent != 0xffff)
                return false;
        }
        return true;
    }
    case GE_GAME_EVENT: return sv_remote_game_event_allowed(from, P);
    default: return false;
    }
}
#endif

void xrServer::Process_event(NET_Packet& P, ClientID sender)
{
#ifdef SLOW_VERIFY_ENTITIES
    VERIFY(verify_entities());
#endif

    u32 timestamp;
    u16 type;
    u16 destination;
    u32 MODE = net_flags(TRUE, TRUE);

    // correct timestamp with server-unique-time (note: direct message correction)
    P.r_u32(timestamp);

    // read generic info
    P.r_u16(type);
    P.r_u16(destination);

    CSE_Abstract* receiver = game->get_entity_from_eid(destination);
#if defined(XR_PLATFORM_ANDROID)
    // Защита сервера: что удалённому клиенту делать с чужими объектами и состоянием игры нельзя.
    {
        xrClientData* const from = ID_to_client(sender);
        if (from && sv_untrusted(from) && !sv_remote_event_allowed(this, from, type, receiver, P))
        {
            static u32 reported[256]{};
            const u32 n = ++reported[type & 0xff];
            if (n <= 20 || n % 1000 == 0)
                Msg("! Защита сервера: событие %u от 0x%08x отброшено (всего %u)", u32(type), sender.value(), n);
            return;
        }
    }
    // События присылают клиенты -- в сетевой игре любые. Всё, что ниже
    // роняло сервер по R_ASSERT или нулевому указателю, -- пропускается.
    if (receiver && !receiver->owner)
    {
        Msg("! SV: событие %u для объекта без владельца [%u] -- пропущено", u32(type), u32(destination));
        return;
    }
#endif
    if (receiver)
    {
        R_ASSERT(receiver->owner);
        receiver->OnEvent(P, type, timestamp, sender);
    };

    switch (type)
    {
    case GE_GAME_EVENT:
    {
        u16 game_event_type;
        P.r_u16(game_event_type);
        game->AddDelayedEvent(P, game_event_type, timestamp, sender);
    }
    break;
    case GE_INFO_TRANSFER:
    case GE_WPN_STATE_CHANGE:
    case GE_ZONE_STATE_CHANGE:
    case GE_ACTOR_JUMPING:
    case GEG_PLAYER_PLAY_HEADSHOT_PARTICLE:
    case GEG_PLAYER_ATTACH_HOLDER:
    case GEG_PLAYER_DETACH_HOLDER:
    case GEG_PLAYER_ITEM2SLOT:
    case GEG_PLAYER_ITEM2BELT:
    case GEG_PLAYER_ITEM2RUCK:
    case GE_GRENADE_EXPLODE: { SendBroadcast(BroadcastCID, P, MODE);
    }
    break;
    case GEG_PLAYER_ACTIVATEARTEFACT:
    {
        Process_event_activate(P, sender, timestamp, destination, P.r_u16(), true);
        break;
    };
    case GE_INV_ACTION:
    {
        xrClientData* CL = ID_to_client(sender);
        if (CL)
            CL->net_Ready = TRUE;
        if (SV_Client)
            SendTo(SV_Client->ID, P, net_flags(TRUE, TRUE));
    }
    break;
    case GE_RESPAWN:
    {
        CSE_Abstract* E = receiver;
#if defined(XR_PLATFORM_ANDROID)
        if (E && !E->s_flags.is(M_SPAWN_OBJECT_PHANTOM))
            break;
#endif
        if (E)
        {
            R_ASSERT(E->s_flags.is(M_SPAWN_OBJECT_PHANTOM));

            svs_respawn R;
            R.timestamp = timestamp + E->RespawnTime * 1000;
            R.phantom = destination;
            q_respawn.insert(R);
        }
    }
    break;
    case GE_TRADE_BUY:
    case GE_OWNERSHIP_TAKE:
    {
        Process_event_ownership(P, sender, timestamp, destination);
        VERIFY(verify_entities());
    }
    break;
    case GE_OWNERSHIP_TAKE_MP_FORCED:
    {
        Process_event_ownership(P, sender, timestamp, destination, TRUE);
        VERIFY(verify_entities());
    }
    break;
    case GE_TRADE_SELL:
    case GE_OWNERSHIP_REJECT:
    case GE_LAUNCH_ROCKET:
    {
        Process_event_reject(P, sender, timestamp, destination, P.r_u16());
        VERIFY(verify_entities());
    }
    break;
    case GE_DESTROY:
    {
        Process_event_destroy(P, sender, timestamp, destination, NULL);
        VERIFY(verify_entities());
    }
    break;
    case GE_TRANSFER_AMMO:
    {
        u16 id_entity;
        P.r_u16(id_entity);
        CSE_Abstract* e_parent = receiver; // кто забирает (для своих нужд)
        CSE_Abstract* e_entity = game->get_entity_from_eid(id_entity); // кто отдает
        if (!e_entity)
            break;
        if (0xffff != e_entity->ID_Parent)
            break; // this item already taken
#if defined(XR_PLATFORM_ANDROID)
        if (!e_parent || e_parent->owner != ID_to_client(sender))
            break; // чужой или несуществующий получатель
#endif
        xrClientData* c_parent = e_parent->owner;
        xrClientData* c_from = ID_to_client(sender);
        R_ASSERT(c_from == c_parent); // assure client ownership of event

        // Signal to everyone (including sender)
        SendBroadcast(BroadcastCID, P, MODE);

        // Perfrom real destroy
        entity_Destroy(e_entity);
        VERIFY(verify_entities());
    }
    break;
    case GE_HIT:
    case GE_HIT_STATISTIC:
    {
        P.r_pos -= 2;
        if (type == GE_HIT_STATISTIC)
        {
            P.B.count -= 4;
            P.w_u32(sender.value());
        };
        game->AddDelayedEvent(P, GAME_EVENT_ON_HIT, 0, ClientID());
    }
    break;
    case GE_ASSIGN_KILLER:
    {
        u16 id_src;
        P.r_u16(id_src);

        CSE_Abstract* e_dest = receiver; // кто умер
        // this is possible when hit event is sent before destroy event
        if (!e_dest)
            break;

        CSE_ALifeCreatureAbstract* creature = smart_cast<CSE_ALifeCreatureAbstract*>(e_dest);
        if (creature)
            creature->set_killer_id(id_src);

        //		Msg							("[%d][%s] killed [%d][%s]",id_src,id_src==u16(-1) ? "UNKNOWN" :
        // game->get_entity_from_eid(id_src)->name_replace(),id_dest,e_dest->name_replace());

        break;
    }
    case GE_CHANGE_VISUAL:
    {
        CSE_Visual* visual = smart_cast<CSE_Visual*>(receiver);
        VERIFY(visual);
#if defined(XR_PLATFORM_ANDROID)
        if (!visual)
            break;
#endif
        string256 tmp;
        P.r_stringZ(tmp);
        visual->set_visual(tmp);
    }
    break;
    case GE_DIE:
    {
        // Parse message

        u16 id_src;
        P.r_u16(id_src);

        [[maybe_unused]] xrClientData* l_pC = ID_to_client(sender);
        VERIFY(game && l_pC);

#ifndef MASTER_GOLD
        u16 id_dest = destination;

        if ((game->Type() != eGameIDSingle) && l_pC && l_pC->owner)
        {
            Msg("* [%2d] killed by [%2d] - sended by [0x%08x]", id_dest, id_src, l_pC->ID.value());
        }
#endif // #ifndef MASTER_GOLD

        CSE_Abstract* e_dest = receiver; // кто умер
        // this is possible when hit event is sent before destroy event
        if (!e_dest)
            break;

#ifndef MASTER_GOLD
        if (game->Type() != eGameIDSingle)
            Msg("* [%2d] is [%s:%s]", id_dest, e_dest->s_name.c_str(), e_dest->name_replace());
#endif // #ifndef MASTER_GOLD

        CSE_Abstract* e_src = game->get_entity_from_eid(id_src); // кто убил
        if (!e_src)
        {
            xrClientData* C = (xrClientData*)game->get_client(id_src);
            if (C)
                e_src = C->owner;
        };
        VERIFY(e_src);
        if (!e_src)
        {
            Msg("! ERROR: SV: src killer not exist.");
            return;
        }
//			R_ASSERT2			(e_dest && e_src, "Killer or/and being killed are offline or not exist at all :(");
#ifndef MASTER_GOLD
        if (game->Type() != eGameIDSingle)
            Msg("* [%2d] is [%s:%s]", id_src, e_src->s_name.c_str(), e_src->name_replace());
#endif // #ifndef MASTER_GOLD

        game->on_death(e_dest, e_src);

        xrClientData* c_src = e_src->owner; // клиент, чей юнит убил
#if defined(XR_PLATFORM_ANDROID)
        if (!c_src || !c_src->owner)
            break;
#endif

        if (c_src->owner->ID == id_src)
        {
            // Main unit
            P.w_begin(M_EVENT);
            P.w_u32(timestamp);
            P.w_u16(type);
            P.w_u16(destination);
            P.w_u16(id_src);
            P.w_clientID(c_src->ID);
        }

        SendBroadcast(BroadcastCID, P, MODE);

        //////////////////////////////////////////////////////////////////////////
        //
        if (game->Type() == eGameIDSingle)
        {
            P.w_begin(M_EVENT);
            P.w_u32(timestamp);
            P.w_u16(GE_KILL_SOMEONE);
            P.w_u16(id_src);
            P.w_u16(destination);
            SendTo(c_src->ID, P, net_flags(TRUE, TRUE));
        }
        //////////////////////////////////////////////////////////////////////////

        VERIFY(verify_entities());
    }
    break;
    case GE_ADDON_ATTACH:
    case GE_ADDON_DETACH: { SendBroadcast(BroadcastCID, P, net_flags(TRUE, TRUE));
    }
    break;
    case GE_CHANGE_POS: {
#if defined(XR_PLATFORM_ANDROID)
        if (!SV_Client)
            break;
#endif
        SendTo(SV_Client->ID, P, net_flags(TRUE, TRUE));
    }
    break;
    case GE_INSTALL_UPGRADE:
    {
        shared_str upgrade_id;
        P.r_stringZ(upgrade_id);
        CSE_ALifeInventoryItem* iitem = smart_cast<CSE_ALifeInventoryItem*>(receiver);
        if (!iitem)
        {
            break;
        }
        iitem->add_upgrade(upgrade_id);
    }
    break;
    case GE_INV_BOX_STATUS:
    {
        u8 can_take, closed;
        P.r_u8(can_take);
        P.r_u8(closed);
        shared_str tip_text;
        P.r_stringZ(tip_text);

        CSE_ALifeInventoryBox* box = smart_cast<CSE_ALifeInventoryBox*>(receiver);
        if (!box)
        {
            break;
        }
        box->m_can_take = (can_take == 1);
        box->m_closed = (closed == 1);
        box->m_tip_text._set(tip_text);
    }
    break;
    case GE_INV_OWNER_STATUS:
    {
        u8 can_take, closed;
        P.r_u8(can_take);
        P.r_u8(closed);

        CSE_ALifeTraderAbstract* iowner = smart_cast<CSE_ALifeTraderAbstract*>(receiver);
        if (!iowner)
        {
            break;
        }
        iowner->m_deadbody_can_take = (can_take == 1);
        iowner->m_deadbody_closed = (closed == 1);
    }
    break;

    case GEG_PLAYER_DISABLE_SPRINT:
    case GEG_PLAYER_WEAPON_HIDE_STATE: { SendTo(SV_Client->ID, P, net_flags(TRUE, TRUE));
#ifdef SLOW_VERIFY_ENTITIES
        VERIFY(verify_entities());
#endif
    }
    break;
    case GEG_PLAYER_ACTIVATE_SLOT:
    case GEG_PLAYER_ITEM_EAT: { SendTo(SV_Client->ID, P, net_flags(TRUE, TRUE));
#ifdef SLOW_VERIFY_ENTITIES
        VERIFY(verify_entities());
#endif
    }
    break;
    case GEG_PLAYER_USE_BOOSTER:
    {
        if (receiver && receiver->owner && (receiver->owner != SV_Client))
        {
            NET_Packet tmp_packet;
            CGameObject::u_EventGen(tmp_packet, GEG_PLAYER_USE_BOOSTER, receiver->ID);
            SendTo(receiver->owner->ID, P, net_flags(TRUE, TRUE));
        }
    }
    break;
    case GEG_PLAYER_ITEM_SELL: { game->OnPlayer_Sell_Item(sender, P);
    }
    break;
    case GE_TELEPORT_OBJECT: { game->teleport_object(P, destination);
    }
    break;
    case GE_ADD_RESTRICTION: { game->add_restriction(P, destination);
    }
    break;
    case GE_REMOVE_RESTRICTION: { game->remove_restriction(P, destination);
    }
    break;
    case GE_REMOVE_ALL_RESTRICTIONS: { game->remove_all_restrictions(P, destination);
    }
    break;
    case GE_MONEY:
    {
        CSE_Abstract* e_dest = receiver;
        CSE_ALifeTraderAbstract* pTa = smart_cast<CSE_ALifeTraderAbstract*>(e_dest);
#if defined(XR_PLATFORM_ANDROID)
        if (!pTa) // наблюдатель, ещё не созданный или не торговец -- денег нет
            break;
#endif
        pTa->m_dwMoney = P.r_u32();
    }
    break;
    case GE_FREEZE_OBJECT: break;
    case GE_REQUEST_PLAYERS_INFO: { SendPlayersInfo(sender);
    }
    break;
    default:
#if defined(XR_PLATFORM_ANDROID)
        // Событие чужого формата (клиент оригинального ЧН): не ронять сервер.
        Msg("! Сервер: событие %u от клиента 0x%08x не поддерживается -- пропущено", u32(type), sender.value());
#else
        R_ASSERT2(0, "Game Event not implemented!!!");
#endif
        break;
    }
}
