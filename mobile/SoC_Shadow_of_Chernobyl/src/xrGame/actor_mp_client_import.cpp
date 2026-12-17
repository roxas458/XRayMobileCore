#include "StdAfx.h"
#include "xrNetServer/NET_Shared.h" // g_net_original_cs
#include "actor_mp_client.h"
#include "Inventory.h"
#include "Level.h"
#include "GamePersistent.h"
#include "game_cl_base.h"
#include "xrEngine/CameraBase.h"

#include "xrPhysics/phvalide.h"

#if defined(XR_PLATFORM_ANDROID)
#include "xrServer.h"

static bool actor_state_finite(const actor_mp_state& s)
{
    const auto vec = [](const Fvector& v, float limit) {
        return _valid(v) && _abs(v.x) < limit && _abs(v.y) < limit && _abs(v.z) < limit;
    };
    const auto num = [](float f, float limit) { return std::isfinite(f) && _abs(f) < limit; };
    return num(s.physics_quaternion.x, 2.f) && num(s.physics_quaternion.y, 2.f) &&
        num(s.physics_quaternion.z, 2.f) && num(s.physics_quaternion.w, 2.f) &&
        vec(s.physics_angular_velocity, 1e4f) && vec(s.physics_linear_velocity, 1e4f) &&
        vec(s.physics_force, 1e7f) && vec(s.physics_torque, 1e7f) && vec(s.physics_position, 1e6f) &&
        vec(s.logic_acceleration, 1e4f) && num(s.model_yaw, 1e3f) && num(s.camera_yaw, 1e3f) &&
        num(s.camera_pitch, 1e3f) && num(s.camera_roll, 1e3f) && num(s.health, 1e3f) && num(s.radiation, 1e3f) &&
        valid_pos(s.position) && valid_pos(s.physics_position) && s.physics_position.distance_to(s.position) < 5.f;
}

// Быстрее этого игрок не бегает (бег с ускорением, артефакты, отбрасывание аномалией) -- с запасом.
constexpr float sv_move_speed = 15.f; // м/с по горизонтали и вверх
constexpr float sv_move_burst = 40.f; // м: рывок, накопленный при задержке сети
constexpr float sv_move_server_moved = 3.f; // м: рядом с позицией на сервере -- сервер сам переставил игрока

bool CActorMP::sv_accept_state(const actor_mp_state& state)
{
    if (!actor_state_finite(state))
    {
        static u32 reported = 0;
        if (reported++ < 20)
            Msg("! Защита сервера: игрок [%u] прислал неверное состояние (позиция или углы) -- отброшено", ID());
        return false;
    }
    if (!OnServer() || Local() || PPhysicsShell())
        return true;

    const u32 now = Device.dwTimeGlobal;
    const Fvector& to = state.position;
    if (!m_sv_move_time)
    {
        m_sv_move_time = now;
        m_sv_move_budget = sv_move_burst;
        m_sv_move_last = to;
        return true;
    }
    m_sv_move_budget = std::min(sv_move_burst, m_sv_move_budget + float(now - m_sv_move_time) * 0.001f * sv_move_speed);
    m_sv_move_time = now;

    // Путь от последней принятой точки: по горизонтали и вверх (падать можно с любой скоростью).
    const auto cost = [&to](const Fvector& from) {
        return _sqrt(_sqr(to.x - from.x) + _sqr(to.z - from.z)) + std::max(0.f, to.y - from.y);
    };
    if (cost(Position()) <= sv_move_server_moved)
    {
        m_sv_move_last = to;
        return true; // рядом с тем, где игрок на сервере (в том числе после перестановки сервером)
    }
    const float path = cost(m_sv_move_last);
    if (path <= m_sv_move_budget)
    {
        m_sv_move_budget -= path;
        m_sv_move_last = to;
        return true;
    }

    // Телепорт или ускорение: позицию не принимаем и возвращаем игрока в последнюю принятую точку.
    static u32 reported = 0;
    if (reported++ < 20 || reported % 500 == 0)
        Msg("! Защита сервера: игрок [%u] переместился на %.1f м при запасе %.1f м -- возвращён (всего %u)", ID(),
            path, m_sv_move_budget, reported);
    if (now - m_sv_move_corrected > 500 && Level().Server)
    {
        m_sv_move_corrected = now;
        CSE_Abstract* entity = Level().Server->ID_to_entity(ID());
        if (entity && entity->owner)
        {
            NET_Packet move;
            u_EventGen(move, GE_MOVE_ACTOR, ID());
            move.w_vec3(m_sv_move_last);
            move.w_vec3(Fvector().set(-r_torso.pitch, r_model_yaw, 0.f));
            Level().Server->SendTo(entity->owner->ID, move, net_flags(TRUE, TRUE));
        }
    }
    return false;
}
#endif

void CActorMP::net_Import(NET_Packet& P)
{
    net_update N;

    m_state_holder.read(P);
#if defined(XR_PLATFORM_ANDROID)
    // Состояние игрока присылает его клиент: NaN, бесконечность или точка за пределами уровня роняли
    // сервер (R_ASSERT) и физику. На сервере ещё и скорость перемещения -- без телепортов.
    if (!sv_accept_state(m_state_holder.state()))
        return;
#else
    R_ASSERT2(valid_pos(m_state_holder.state().position), "imported bad position");
#endif

#if defined(XR_PLATFORM_ANDROID)
    {
        // Отладка (3.10): эхо своего актёра от сервера против настоящей позиции.
        extern int g_net_compat_dump;
        if (g_net_compat_dump && Local() && OnClient())
        {
            static u32 last = 0;
            const Fvector& e = m_state_holder.state().position;
            const Fvector& c = Position();
            Msg("~ сеть: эхо актёра (%.2f %.2f %.2f) время %u, сейчас (%.2f %.2f %.2f) время %u, отстаёт %.2f м, интервал %u мс",
                e.x, e.y, e.z, m_state_holder.state().time, c.x, c.y, c.z, Level().timeServer(), c.distance_to(e),
                Device.dwTimeGlobal - last);
            last = Device.dwTimeGlobal;
        }
    }
#endif
    /*if (m_i_am_dead)
        return;*/

    if (OnClient())
    {
        /*#ifdef DEBUG
                if (GetfHealth() != m_state_holder.state().health)
                    Msg("net_Import: [%d][%s], is going to set health to %2.04f", this->ID(), Name(),
        m_state_holder.state().health);
        #endif*/

        game_PlayerState* ps = Game().GetPlayerByGameID(this->object_id());
        float new_health = m_state_holder.state().health;
        if (GetfHealth() < new_health)
        {
            SetfHealth(new_health);
        }
        else
        {
            if (!ps || !ps->testFlag(GAME_PLAYER_FLAG_INVINCIBLE))
            {
                SetfHealth(new_health);
            }
        }
    }

    if (PPhysicsShell() != NULL)
    {
        return;
    }

    if (OnClient())
        SetfRadiation(m_state_holder.state().radiation * 100.0f);

    u16 ActiveSlot = m_state_holder.state().inventory_active_slot;

#if defined(XR_PLATFORM_ANDROID)
    // Оригинальный сервер ЧН 1.5.10 шлёт и нам самим наш актёр -- со слотом,
    // который мы сообщили ему полкруга назад. Пока идёт смена оружия, это ещё
    // старый слот, и клиент возвращал старое оружие: сменить оружие в сетевой
    // игре было нельзя. Свой слот от сервера принимаем, только если он
    // расходится с нашим дольше полутора секунд -- значит, сервер сменил его
    // сам (возрождение, отобрали оружие).
    bool accept_slot = true;
    if (OnClient() && Local() && g_net_original_cs)
    {
        if (inventory().GetActiveSlot() == ActiveSlot)
            m_cs_slot_mismatch_since = 0;
        else
        {
            if (!m_cs_slot_mismatch_since)
                m_cs_slot_mismatch_since = Device.dwTimeGlobal;
            accept_slot = Device.dwTimeGlobal - m_cs_slot_mismatch_since > 1500;
            if (accept_slot)
                m_cs_slot_mismatch_since = 0;
        }
    }
    if (accept_slot && OnClient() && (inventory().GetActiveSlot() != ActiveSlot))
#else
    if (OnClient() && (inventory().GetActiveSlot() != ActiveSlot))
#endif
    {
#ifdef DEBUG
        Msg("Client-SetActiveSlot[%d][%d]", ActiveSlot, Device.dwFrame);
#endif // #ifdef DEBUG
        inventory().SetActiveSlot(ActiveSlot);
    }

    N.mstate = m_state_holder.state().body_state_flags;

    N.dwTimeStamp = m_state_holder.state().time;
    N.p_pos = m_state_holder.state().position;

    N.o_model = m_state_holder.state().model_yaw;
    N.o_torso.yaw = m_state_holder.state().camera_yaw;
    N.o_torso.pitch = m_state_holder.state().camera_pitch;
    N.o_torso.roll = m_state_holder.state().camera_roll;

    if (N.o_torso.roll > PI)
        N.o_torso.roll -= PI_MUL_2;

    {
#if defined(XR_PLATFORM_ANDROID)
        // Чужой игрок: углы не ставим из пакета прямо -- их плавно ведёт интерполяция
        // (make_Interpolation); запись «сырых» углов на каждый пакет делала у наблюдаемого
        // игрока ступенчатое дрожание камеры, неба и оружия (3.10, сервер оригинала).
        if (Level().IsDemoPlay() || OnServer() || (Remote() && !m_bInterpolate))
#else
        if (Level().IsDemoPlay() || OnServer() || Remote())
#endif
        {
            unaffected_r_torso.yaw = N.o_torso.yaw;
            unaffected_r_torso.pitch = N.o_torso.pitch;
            unaffected_r_torso.roll = N.o_torso.roll;

            cam_Active()->yaw = -N.o_torso.yaw;
            cam_Active()->pitch = N.o_torso.pitch;
        };
    };

    // CSE_ALifeCreatureActor
    N.p_accel = m_state_holder.state().logic_acceleration;

    process_packet(N);

    net_update_A N_A;
    m_States.clear();

    N_A.State.enabled = m_state_holder.state().physics_state_enabled;
    N_A.State.angular_vel = m_state_holder.state().physics_angular_velocity;
    N_A.State.linear_vel = m_state_holder.state().physics_linear_velocity;
    N_A.State.force = m_state_holder.state().physics_force;
    N_A.State.torque = m_state_holder.state().physics_torque;
    N_A.State.position = m_state_holder.state().physics_position;
    N_A.State.quaternion = m_state_holder.state().physics_quaternion;

    // interpolcation
    postprocess_packet(N_A);
}

void CActorMP::postprocess_packet(net_update_A& N_A)
{
    if (!NET.empty())
        N_A.dwTimeStamp = NET.back().dwTimeStamp;
    else
        N_A.dwTimeStamp = Level().timeServer();

    N_A.State.previous_position = N_A.State.position;
    N_A.State.previous_quaternion = N_A.State.quaternion;

    if ((Local() && OnClient()) || !g_Alive())
        return;

    {
        //-----------------------------------------------
        if (!NET_A.empty() && N_A.dwTimeStamp < NET_A.back().dwTimeStamp)
            return;
        if (!NET_A.empty() && N_A.dwTimeStamp == NET_A.back().dwTimeStamp)
        {
            NET_A.back() = N_A;
        }
        else
        {
            VERIFY(valid_pos(N_A.State.position));
            NET_A.push_back(N_A);
            if (NET_A.size() > 5)
                NET_A.pop_front();
        };

        if (!NET_A.empty())
            m_bInterpolate = true;
    };

    Level().AddObject_To_Objects4CrPr(this);
    CrPr_SetActivated(false);
    CrPr_SetActivationStep(0);
}

void CActorMP::process_packet(net_update& N)
{
    if (Local() && OnClient())
        return;

    if (!NET.empty() && (N.dwTimeStamp < NET.back().dwTimeStamp))
        return;

    if (g_Alive())
    {
        setVisible((BOOL)!HUDview());
        setEnabled(TRUE);
    };

    if (!NET.empty() && (N.dwTimeStamp == NET.back().dwTimeStamp))
    {
        NET.back() = N;
        return;
    }

    NET.push_back(N);

    if (NET.size() > 5)
        NET.pop_front();
}
