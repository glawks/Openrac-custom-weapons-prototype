// What the core asks of a game backend. Declared in phase 2 so the boundary is fixed early;
// implemented in phase 3 by src/backend/rac2 (and, for an SDK version, possibly by a RaC1 backend
// over rac1_weapon_register). Nothing in src/core calls it yet.
//
// A backend owns every native detail: which native item ids it borrows, when it binds a weapon to
// one, how it equips it and how it reads ammo back. The core only says which weapon should be in
// hand and keeps each weapon's state.
#pragma once

#include "core/weapon.hpp"

namespace orw {

class Registry;

class Backend {
public:
    virtual ~Backend() = default;

    // A short name for logs ("rac2-ntsc").
    virtual const char* name() const = 0;

    // Whether the backend can show custom weapons at all on this disc (it has at least one
    // verified borrowed id). False keeps the registry usable but nothing reaches the engine.
    virtual bool ready() const = 0;

    // Put weapon `h` in hand (kNoWeapon: give the hand back to the game). Asynchronous: the
    // engine finishes a switch over several ticks. Returns Ok when the request was accepted.
    virtual Result request_hand(Registry& registry, Handle h) = 0;

    // The weapon the engine actually has in hand now, as far as the backend can tell (kNoWeapon:
    // a vanilla item or nothing).
    virtual Handle in_hand() const = 0;

    // Once a game tick, after the game's: sync ammo both ways, finish pending switches, repair
    // after respawn or level load.
    virtual void tick(Registry& registry) = 0;

    // Around the game's save: put every borrowed id's bytes back to vanilla, then restore them.
    virtual void before_game_save(Registry& registry) = 0;
    virtual void after_game_save(Registry& registry) = 0;
};

}  // namespace orw
