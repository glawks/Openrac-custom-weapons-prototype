// The RaC2 backend: shows custom weapons through one borrowed native item id (Approach A,
// docs/05-phase3-plan.md).
//
// Every custom weapon shares the proxy id. The weapon bound to it decides what the proxy's record
// row holds (a copy of a stock weapon's row, its "presentation"), and the backend keeps the
// proxy's ammo equal to that weapon's own ammo in the registry. To change which custom weapon is
// bound while the proxy is in hand, the backend puts the wrench in hand first, so the game makes
// the held weapon again from the new row.
//
// Engine-free: everything native goes through Engine, so this is unit-tested on the host.
#pragma once

#include "backend/rac2/engine.hpp"
#include "core/backend.hpp"
#include "core/registry.hpp"

#include <cstdint>

namespace orw::rac2 {

class ProxyBackend final : public Backend {
public:
    // The verified borrowed id and the item the switch passes through.
    static constexpr int kProxyId = 33;
    static constexpr int kWrenchId = 10;
    // Ticks a switch step may take before it is given up.
    static constexpr int kStepTimeoutTicks = 90;
    // Ticks after a level starts before the weapon that was in hand is put back.
    static constexpr int kRestoreDelayTicks = 30;

    // `enabled`: whether this disc's proxy id is verified (false on discs not probed yet: the
    // backend then does nothing and ready() is false).
    ProxyBackend(Engine& engine, bool enabled, const char* name);

    // Whether `presentation` is a stock weapon this backend can show (30 Lancer, 42 Gravity Bomb:
    // both are given at every level start, so their classes are always loaded).
    static bool valid_presentation(std::uint32_t presentation);

    // ---- Backend ----
    const char* name() const override { return m_name; }
    bool ready() const override;
    Result request_hand(Registry& registry, Handle h) override;
    Handle in_hand() const override;
    void tick(Registry& registry) override;
    void before_game_save(Registry& registry) override;
    void after_game_save(Registry& registry) override;

    // ---- what the mod's hooks ask ----

    // Weapon_TakeAmmo, before the original: a shot of the proxy is a shot of the bound weapon.
    // `item` is as the game passes it (-1: the one in hand).
    void before_take_ammo(Registry& registry, int item);
    // Weapon_TakeAmmo, after the original: put the bound weapon's ammo back over the game's.
    void after_take_ammo(Registry& registry, int item);
    // Weapon_LevelUp: whether to block the step. The proxy never levels up, and neither does the
    // presentation's real weapon while the proxy is in hand (the stock weapon code credits kills
    // to its own id, so a custom weapon's kills would otherwise level the real weapon up).
    bool block_level_up(const Registry& registry, int item) const;
    // on_pad: whether to hold the fire button up (the proxy is in hand and its weapon cannot fire).
    bool fire_blocked(const Registry& registry) const;

    // Level_Load ran (a new level, or the same one again after a death): the rows were loaded
    // again, so the next tick treats it as a level start.
    void level_loaded() { m_level = -100; }

    // A save was loaded or a new game started: forget the binding (the game's bytes are new).
    void reset();

    // For logs and the test UI.
    Handle bound() const { return m_bound; }
    bool switching() const { return m_phase != Phase::Idle; }

private:
    enum class Phase { Idle, Unholster, Equip };

    void prepare_row(const Registry& registry, Handle h);
    void sync_ammo(const Registry& registry);
    void start_equip(Registry& registry);
    void fail(Registry& registry, const char* why);
    void unbind();
    void logf(const char* fmt, ...);
    int resolve(int item) const;

    Engine& m_engine;
    bool m_enabled;
    const char* m_name;

    Handle m_bound = kNoWeapon;      // whose presentation the proxy row holds
    Handle m_want = kNoWeapon;       // what a pending switch puts in hand
    Phase m_phase = Phase::Idle;
    int m_wait = 0;
    int m_level = -100;
    int m_restore_in = 0;            // ticks until a weapon is put back after a level start
    Handle m_restore = kNoWeapon;
    int m_last_hand = -1;
    // The presentation's experience when the proxy came into hand: kills with the proxy credit the
    // real weapon (in-game test, run 1), so anything above it is taken back each tick.
    std::int32_t m_xp_presentation = 0;

    // What the save hook took away from the proxy's bytes.
    bool m_saved_owned = false;
    std::int32_t m_saved_ammo = 0;
    int m_saved_hand_slot = 0;
    bool m_in_save = false;
};

}  // namespace orw::rac2
