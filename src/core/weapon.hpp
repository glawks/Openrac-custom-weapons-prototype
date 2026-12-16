// The custom weapon framework's core types: what a weapon is, independent of any game.
//
// Nothing in src/core includes an SDK or game header, and no native item id appears here. A game
// backend (src/backend/<game>/) maps weapons onto the engine; the core never knows how.
#pragma once

#include <cstdint>
#include <string>

namespace orw {

// A registered weapon for this session: 1 up, in registration order; 0 is "none". Stable from
// registration until the program ends. Never saved and never sent over a network: the weapon's
// string id is what lasts.
using Handle = std::uint32_t;
inline constexpr Handle kNoWeapon = 0;

// What a call returns. Mirrors OpenRAC's own result codes where one exists.
enum class Result {
    Ok,
    InvalidId,      // the id is malformed or not under the caller's mod id
    InvalidField,   // another field of the definition is out of range
    Taken,          // the id is registered already
    Closed,         // registration is closed (after on_mods_loaded)
    Unknown,        // no such weapon
    NotOwned,       // the weapon is not owned
    NotAvailable,   // the weapon is owned but switched off (locked, out of ammo, ...)
    Cooldown,       // the weapon is still cooling down
    NoAmmo,         // not enough ammo for a shot
    BadData,        // saved data that cannot be read
};

const char* to_string(Result r);

// Bits of WeaponDef::flags.
enum WeaponFlags : std::uint32_t {
    kFlagNone = 0,
    kFlagStartsOwned = 1u << 0,      // owned from a new game, without a grant
    kFlagDryFire = 1u << 1,          // selectable with no ammo left
};

// What a mod registers. Copied by the registry; the mod's strings need not outlive the call.
struct WeaponDef {
    // "<mod-id>/<name>": lowercase letters, digits, '-', '_' and '/', at most 63 characters; the
    // part before the first '/' must be the registering mod's id.
    std::string id;
    // Shown to players: 1 to 40 printable ASCII characters.
    std::string name;
    // Up to 240 printable ASCII characters.
    std::string description;
    // A reference the UI resolves (a mod-relative image path, or "" for the presentation's own).
    std::string icon;
    // Opaque to the core: which stock weapon the backend shows and animates for this weapon.
    std::uint32_t presentation = 0;
    // Ammo: max_ammo 0 is endless. starting_ammo is what a grant gives (0..max_ammo).
    std::int32_t max_ammo = 0;
    std::int32_t starting_ammo = 0;
    // Rounds one shot takes (0 = free).
    std::int32_t ammo_per_shot = 1;
    // Seconds between shots, 0 to 60.
    float cooldown_seconds = 0.0f;
    std::uint32_t flags = kFlagNone;
};

// A weapon's state, kept by the registry per weapon. Nothing here is shared between weapons, so
// two weapons that a backend shows through the same native id still have their own ammo,
// cooldown and availability.
struct WeaponState {
    bool owned = false;
    bool available = true;           // false: owned but not selectable (a lock a mod sets)
    std::int32_t ammo = 0;           // meaningless when the definition's max_ammo is 0
    float cooldown_remaining = 0.0f; // seconds until the next shot
    std::uint32_t shots = 0;         // shots fired this session (diagnostics)
};

}  // namespace orw
