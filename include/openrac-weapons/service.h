/* openrac-weapons' service for other mods. Version 1 is STABLE since openrac-weapons 0.22.0.
 *
 * SPDX-License-Identifier: MIT
 *
 * A mod that adds a custom weapon finds this table in its on_mods_loaded callback:
 *
 *     const orw_service_v1* orw = mod.service<orw_service_v1>(ORW_SERVICE_NAME, 1);
 *
 * and registers its weapons there (registration closes at the game's first tick). openrac-weapons
 * shows each one through its borrowed item id, keeps its ammo, XP and levels in its own save data,
 * and credits its kills. A weapon with ORW_FIRE_CUSTOM fires nothing of the game's: the framework
 * hands the fire button to the weapon's trigger callback each tick it is in hand, and the weapon
 * fires its own shots, asking `shoot` for each (ammo and fire rate) and posting hits with
 * `post_hit` (the game counts them as the weapon in hand, so kills give it XP).
 *
 * Every call is from the game thread (a mod's tick or the trigger callback). Handles are 1 up;
 * 0 is none. Calls return ORW_OK (0) or a negative ORW_E_* value.
 *
 * Stability (v1): nothing in this file changes meaning, type or place. New calls and new struct
 * fields are only ever added at the END, so check a table's or struct's `size` before using a
 * field added after the first release (each says "Since openrac-weapons x.y.z"). A field is only
 * read when `size` reaches its end, and a new field starts at or after the struct's old sizeof
 * (never in its tail padding, which old mods leave unset). A change that
 * cannot be made that way becomes version 2, offered beside version 1.
 *
 * RaC2 only: `look` and `post_hit`'s victim are RaC2's item ids and moby slots.
 *
 * Catalog (since 0.22.0): a mod that shows weapons rather than adds them (a weapon wheel such as
 * EQS) lists them with `count` and `describe`, finds one with `find`, and equips one with `equip`.
 * Every registered weapon shows in the game as the borrowed item `item` (one item for all of
 * them), so a mod that puts items in quick select slots must not treat that item as a stock one.
 */
#ifndef OPENRAC_WEAPONS_SERVICE_H
#define OPENRAC_WEAPONS_SERVICE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ORW_SERVICE_NAME "openrac-weapons/registry"
#define ORW_SERVICE_VERSION 1u

#define ORW_OK 0
#define ORW_E_INVALID (-1)    /* a bad argument or definition (the log says which field) */
#define ORW_E_CLOSED (-2)     /* registration is closed */
#define ORW_E_DUPLICATE (-3)  /* that id is registered already */
#define ORW_E_NOT_IN_HAND (-4) /* the weapon is not the one in hand */
#define ORW_E_NO_AMMO (-5)
#define ORW_E_COOLDOWN (-6)
#define ORW_E_UNAVAILABLE (-7) /* not owned, switched off, or the game cannot act now */

/* orw_weapon_desc.flags */
#define ORW_FLAG_STARTS_OWNED 0x1u
#define ORW_FLAG_DRY_FIRE 0x2u   /* selectable with no ammo left */
#define ORW_FIRE_CUSTOM 0x4u     /* the weapon fires its own shots (the trigger callback) */

#define ORW_MAX_LEVELS 8

/* A weapon to register. Strings are copied. */
typedef struct orw_weapon_desc {
    uint32_t size;            /* sizeof(orw_weapon_desc) */
    const char* owner;        /* the registering mod's id */
    const char* id;           /* "<owner>/<name>", lowercase letters, digits, '-', '_' */
    const char* name;         /* shown in the HUD and menus */
    const char* description;
    uint32_t look;            /* RaC2: the stock weapon whose hand pose (and fire, without
                                 ORW_FIRE_CUSTOM) it borrows: item | versions << 8 */
    int32_t max_ammo;         /* 0 endless */
    int32_t starting_ammo;
    float cooldown_seconds;   /* between two shots */
    uint32_t flags;           /* ORW_FLAG_*, ORW_FIRE_CUSTOM */
    uint32_t level_count;     /* 0 or 2..ORW_MAX_LEVELS */
    uint32_t level_xp[ORW_MAX_LEVELS - 1];       /* XP to reach level 2, 3, ... */
    int32_t level_max_ammo[ORW_MAX_LEVELS];      /* the ammo cap at each level */
    float xp_scale;           /* 0 means 1: a kill's XP times this */
    int32_t ammo_price;       /* bolts a round, 0 none */
    /* Its own model in hand (optional): a .glb in the prepared data of an installed game,
     * `model_game` ("rac1") and the path under port/<version>/ ("level_00/mobys/moby_168.glb").
     * openrac-weapons copies it (and the pictures it names) into its own folder at registration. */
    const char* model_game;
    const char* model_source;
    float model_scale;        /* 0 means 1 */
    float model_offset[3];
    float model_rotation[3];  /* degrees, x then y then z */
    /* ---- since openrac-weapons 0.24.0 (older mods pass a smaller `size`) ---- */
    int32_t reserved0;        /* 0: the first release's padding (its sizeof included it) */
    int32_t price;            /* bolts at the vendor's custom page; 0 not sold there */
    /* ---- since openrac-weapons 0.28.0 ---- */
    /* A model for menus only (optional; the vendor's preview): a .glb in an installed game's
     * prepared data, as model_game/model_source, copied into openrac-weapons' folder at
     * registration. For a weapon that draws its own hand model and so passes no model_*. Without
     * it, menus use model_* if given, else the look's own model. */
    const char* menu_model_game;
    const char* menu_model_source;
    float menu_model_scale;       /* 0 means 1; since 0.31.0 the vendor fits the size itself and uses this only when it cannot measure the look's stock mesh */
    float menu_model_offset[3];
    float menu_model_rotation[3]; /* degrees, x then y then z */
} orw_weapon_desc;

/* What the trigger callback is told each tick the weapon is in hand. */
typedef struct orw_trigger {
    uint32_t size;
    uint32_t weapon;          /* the handle */
    int32_t held;             /* the fire button is down */
    int32_t pressed;          /* it went down this tick */
    int32_t ammo;
    uint32_t level;           /* 1 the first (as orw_weapon_info; the comment said 0 until 0.22.0) */
    int32_t ready;            /* shoot would succeed now (ammo and cooldown) */
    float tick_seconds;       /* this disc's tick (1/60 NTSC, 1/50 PAL) */
} orw_trigger;
typedef void (*orw_trigger_fn)(void* user, const orw_trigger* trigger);

typedef struct orw_weapon_info {
    uint32_t size;
    int32_t owned;
    int32_t in_hand;
    int32_t ammo;
    int32_t max_ammo;
    uint32_t xp;
    uint32_t level;
} orw_weapon_info;

/* A weapon as the catalog describes it (since 0.22.0). Strings stay valid for the whole run. */
typedef struct orw_catalog_entry {
    uint32_t size;            /* set to sizeof(orw_catalog_entry) before the call */
    uint32_t weapon;          /* the handle */
    const char* id;           /* "<owner>/<name>" */
    const char* name;
    const char* description;
    uint32_t icon;            /* the game icon it is shown with now (see set_icon) */
    int32_t item;             /* the borrowed game item it shows as (33 on RaC2) */
    int32_t owned;
    int32_t available;        /* owned and not switched off: it can be equipped */
    int32_t in_hand;
} orw_catalog_entry;

typedef struct orw_service_v1 {
    uint32_t size; /* sizeof(orw_service_v1) */
    /* Registers a weapon; `trigger` (with `user`) is called for an ORW_FIRE_CUSTOM one. Writes
     * its handle into *out. */
    int32_t (*register_weapon)(const orw_weapon_desc* desc, orw_trigger_fn trigger, void* user, uint32_t* out);
    /* Takes one shot's ammo and starts the cooldown, as the game's own shot would. */
    int32_t (*shoot)(uint32_t weapon);
    /* Posts a hit to the moby in `victim` (a slot, as moby_list names it) as the weapon in hand:
     * the game counts the hit, and the kill, for this weapon. `position` and `velocity` may be
     * null. */
    int32_t (*post_hit)(uint32_t weapon, int32_t victim, float damage, const float position[3],
                        const float velocity[3]);
    /* Where the weapon's model was drawn last: its 4 by 4 matrix (column-major, model to world).
     * ORW_E_UNAVAILABLE when no model of its is shown. */
    int32_t (*model_frame)(uint32_t weapon, float out[16]);
    int32_t (*info)(uint32_t weapon, orw_weapon_info* out);
    /* Gives the weapon (with its starting ammo) if not owned, and puts it in hand. */
    int32_t (*grant_and_equip)(uint32_t weapon);
    /* Moves its model in the hand (scale 0 means 1; offset in game units; rotation in degrees). */
    int32_t (*set_model_placement)(uint32_t weapon, float scale, const float offset[3], const float rotation[3]);
    /* Since openrac-weapons 0.8.0 (check `size` first): poses its model (a skinned .glb) at
     * `seconds` into its animation `clip` (the clip's index in the .glb), looped if `loop`.
     * ORW_E_UNAVAILABLE when no model of its is shown. */
    int32_t (*model_animate)(uint32_t weapon, int32_t clip, float seconds, int32_t loop);
    /* Since openrac-weapons 0.13.0 (check `size` first): the game icon the weapon is shown with
     * (an item row's +0x3C value: the quick select wheel and the HUD), in place of its look's.
     * RaC2 icon tables are rebuilt with each level, so a mod that installs its own icon installs
     * it after each level load and calls this again; the framework forgets it at the next load.
     * 0 goes back to the look's icon. */
    int32_t (*set_icon)(uint32_t weapon, uint32_t icon);
    /* ---- since openrac-weapons 0.22.0 (check `size` first) ---- */
    /* How many weapons are registered: their handles are 1 to count. Final once registration
     * closes (the game's first tick). */
    uint32_t (*count)(void);
    /* Fills *out (set out->size first) for a weapon. */
    int32_t (*describe)(uint32_t weapon, orw_catalog_entry* out);
    /* The handle of the weapon with this id, into *out. ORW_E_INVALID when there is none. */
    int32_t (*find)(const char* id, uint32_t* out);
    /* Puts an owned weapon in hand (at the next tick, through the wrench as the menus do).
     * ORW_E_UNAVAILABLE when it is not owned or is switched off. */
    int32_t (*equip)(uint32_t weapon);
    /* Gives the weapon (with its starting ammo the first time) without putting it in hand. */
    int32_t (*grant)(uint32_t weapon);
    /* Adds `amount` rounds (negative takes), clamped to 0..its cap. *leftover (may be null) gets
     * what did not fit. */
    int32_t (*add_ammo)(uint32_t weapon, int32_t amount, int32_t* leftover);
} orw_service_v1;

#ifdef __cplusplus
}
#endif

#endif
