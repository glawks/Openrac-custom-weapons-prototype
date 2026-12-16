# OpenRAC Custom Weapon Framework: architecture design (RaC2)

> Exported from the Claude Doc https://claude.ai/artifact/6kEWn6okuadwBVnJmnSR1z on 2026-12-16. Its diagrams are reproduced as text. Later findings live in the other files in this folder.


2026-12-16

## Summary

**Recommendation.** Build the framework first as a base mod, `openrac-weapons`, that offers two services: a **registry** for weapon mods and a **catalog** for wheels such as EQS. Every custom weapon has a string id (`<mod-id>/<name>`) and its own ammo, level, XP and save data held by the framework. The game only ever sees a small pool of spare native item ids (proxies): **two hand proxies** that alternate on every switch, plus **display proxies** that stand in for custom weapons while a wheel is open. Any number of weapons can share the pool, because a weapon is copied into a proxy only while it is in hand or on screen.

**EQS stays optional in both directions.** Weapon mods require the framework and never name EQS. EQS looks the catalog up at load like it already looks up Weapon Wheel Pause, asks the framework for a proxy id per custom slot, projects it as it projects any native id today, and hands the selected weapon's unique id back. Without the framework EQS behaves exactly as 2.0.2.

**The biggest risk** is that nothing yet proves the game will run a spare id as a weapon on all three releases, or that a proxy can change passenger between equips without stale state. Stages 1 and 2 of the roadmap test exactly that, before any framework code, and each has a named fallback: a weapon that is a stock weapon in costume (no spare ids), or one spare id per weapon (a fixed cap).

**What changed from the investigation.** The investigation recommended borrowed ids in general. This design narrows it: two hand proxies rather than one (Revolverator's single-carrier bugs are the evidence), ids 6, 47 and 48 removed from the candidates (they hold story and seller flags), and a concrete EQS contract including the one change EQS needs even to stay correct, skipping bound proxies in its inventory scan.

**Limits to know about.** The number of custom slots visible on one wheel page is capped by the proxy pool (up to 5 if all seven candidates pass). Multiplayer needs a port change to translate shot ids, and depends on how far RaC2 parties have got.

## Evidence base

This design builds on the earlier [OpenRAC custom weapon registry investigation](https://claude.ai/artifact/DT9LacFa59NjDvuSuYV9w6) and adds four new sources, all read on 2026-12-16 without building or running anything.

| Source | Revision | What it adds |
|---|---|---|
| [glawks/expanded-quick-select](https://github.com/glawks/expanded-quick-select) | `64e822b`, v2.0.2 | How EQS drives the RaC2 native wheel: `src/rac2.cpp` projects pages into the 8 native slots and the HUD cache, then reads the committed slot index |
| [noire342/openrac-mods](https://github.com/noire342/openrac-mods) `revolverator/` | `master` HEAD | A shipped RaC1 custom weapon that shares one native carrier (Walloper, id 18) with a logical key `0x10012`, plus its EQS interop notes |
| OpenRAC `sdk/docs/mods-together.md`, `openrac_mod.h` | `develop` HEAD | Cross-mod services (`service_provide`, `service_find`, `on_mods_loaded`, SDK 1.42) and manifest `requires` and `load.after` |
| rac2-decomp `src/` | pinned `c1fb0816` | Constant-index uses of every candidate spare id; `progress/report.json` reports 8,527 of 8,527 functions matched, so all game code is searchable as C |

The most important new fact: **an id without a name in the item tables is not a free id.** `level_grant_starting_items` (`src/game/00290978-rc2.c`) grants id 47 at every level start unless its owned byte (`g_start_grant_flag_c`, `0x1A7B27`) is set, and sets id 6's owned byte (`g_starting_items_granted`, `0x1A7AFE`) directly as a start flag, which `src/game/003439A0.c` then reads as an item. `g_item_seller_flags` (`0x1A7B28`) is an array that starts at id 48's owned byte and runs into id 49's. Ids 6, 47 and 48 are ruled out as proxies.

## Architecture

*Diagram (as text): mods and wheels talk to the framework; only it touches native ids.*

```text
 Weapon mods                 Wheel mods (EQS, others)        Other gameplay mods
 register, grant, callbacks  read catalog, select by id      grant by string id
        | registry service          | catalog service               | registry service
        v                           v                               v
 +------------------------- openrac-weapons (base mod) -----------------------------+
 | Registry          Catalog              Proxy pool          Swap engine           |
 | string ids, defs  view for wheels      leases spare ids    record, ammo, XP,     |
 | closes at load    present/select/watch 2 hand + display    owned and new bytes   |
 | Equip arbiter     Persistence          Ammo and levels     Party sync            |
 | Item_Equip hook   save sidecar, guard  pickups, XP, vendor registry hash,        |
 | one switch a time                      text slots          shot id mapping       |
 +-----------------------------------------------------------------------------------+
        | named hooks, services, save data, weapon API
 OpenRAC port and SDK: Item_Equip, Save_Serialize, Vendor_*, Text_ById, save_data_set, moby_spawn_live
        | guest memory and native calls
 Ratchet and Clank 2 (PAL, NTSC-U, NTSC-U v2): per-id arrays, item records per level, hero hand, quick select
```

Weapon mods, wheels and other mods talk only to the framework's two services. The framework is the only code that reads or writes per-id arrays, item records or the hero's hand for custom weapons, and it does so through the SDK.

| Module | Responsibility | Uses |
|---|---|---|
| Registry | Accepts weapon definitions during load, checks the id prefix and fields, assigns handles, closes at `on_mods_loaded`, sorts by string id for the party hash | `service_provide`, `on_mods_loaded` |
| Catalog | Read-only entries for UIs, `select`, `present`/`unpresent`, `passenger_of`, `watch`, `revision` | Registry, Proxy pool, Equip arbiter |
| Proxy pool | Holds the verified spare ids per release; lease states Free, Bound, InHand, Quiet; reinstalls records on level load | Per-release proxy table (stage 1 output), `Level_Load` |
| Swap engine | Writes a weapon's record fields, ammo, version row, XP, owned and new bytes into a proxy, and reads them back; restores vanilla bytes | Guest memory, `weapon_record` |
| Equip arbiter | Hooks `Item_Equip`; turns a proxy equip into a weapon switch, serialises switches, runs `on_equip`/`on_holster`, refuses stale proxies | `Item_Equip`, `ApplyHeroEquipmentRequest` |
| Persistence | Sidecar records by string id, dormant records for missing mods, `Save_Serialize` guard | `save_data_set`, `Save_Serialize` |
| Ammo and levels | Spending and pickups, XP and level-up, vendor rows and prices, names in `Text_ById` slots | `Weapon_TakeAmmo`, `Weapon_LevelUp`, `Item_Upgrade`, `Vendor_*`, `Text_ById` |
| Party sync | Registry hash as party rules, shot and held-weapon id translation | `party_rules_publish`, shot relay (needs a port hook) |

## Dependencies

*Diagram (as text): weapon mods require the framework; nothing depends on EQS.*

```text
 Weapon mod A --requires--> openrac-weapons <--requires-- Weapon mod B
 EQS ........optional, found at on_mods_loaded........> openrac-weapons
 Another wheel ..............optional..................> openrac-weapons
 openrac-weapons --uses--> OpenRAC SDK and port (1.42 or later); every mod also calls it directly
 Solid: a manifest requires entry. Dotted: a service looked up at runtime; the mod works without it.
```

Weapon mods list `openrac-weapons` in `requires` and `load.after`. Wheels never list it: EQS looks the catalog up in `on_mods_loaded`, exactly as it already looks up Weapon Wheel Pause, and behaves as 2.0.2 when it is missing. There is no arrow into EQS, so removing EQS changes nothing for the framework or for any weapon mod.

## Borrowed native id management

The framework keeps a small **pool of proxy ids**, verified per release, and binds a custom weapon to a proxy only while the engine has to see it. Recommended pool: two hand proxies, plus optional display proxies for wheels.

### Candidate ids

Every constant-index read or write of the item arrays (version row `0x139568`, ammo `0x139688`, XP `0x139868`, owned `0x1A7AF8`) and every named alias of those bytes was searched across the whole decomp.

| Id | Code references found | Verdict |
|---|---|---|
| 0 | Used as "empty" by quick select slots and EQS (`rac2_inventory.hpp`) | Unsafe |
| 6 | Owned byte is `g_starting_items_granted`; record read in `003439A0.c` | Unsafe |
| 34 | 34 constant reads (`g_throw_weapon_index`, `0x13958A`) | In use |
| 47 | Granted at level start (`00290978-rc2.c`) | Unsafe |
| 48 | Owned byte starts `g_item_seller_flags` | Unsafe |
| 1, 11, 15, 33, 35, 40, 52 | None | Candidates, pending stage 1 |

"None" only rules out direct references. Loops over all 56 ids still see a proxy: `Hero_UpdateCollectionProgress`, `PickLowAmmoWeaponForDrop`, `level_validate_item_list`, `Vendor_BuildList` and EQS's own `sync_inventory` (`src/rac2.cpp`). Their behaviour depends on each candidate's record on the disc (`+0x00` exists, `+0x0C` equip mode, `+0x14` class, `+0x3C` icon), which no checked-in file holds. Stage 1 must dump those records from all three discs.

### Can one proxy carry several custom weapons?

Yes, but not at the same instant, and only if the framework swaps every piece of id-keyed state when the passenger changes. Revolverator proves the pattern in RaC1: one native carrier (id 18) carries a logical key `0x10012`, projected "only for the operation that needs it" (`revolverator/docs/API.md`). Its known bugs (wrong icon and ammo capacity after respawn, per EQS `docs/COMPATIBILITY-API.md`) show exactly where swaps leak.

| State keyed by native id | Where | Swap rule |
|---|---|---|
| Ammo | `0x139688[id]` | Write registry value on bind; read back every tick while bound and on unbind |
| Version row and stats | `0x139568[id]`, record `+0x4A` chain | Point the version row at framework-installed rows; reinstall after each `Level_Load` |
| XP | `0x139868[id]` | Read the delta each tick and credit the bound weapon; zero on bind |
| Owned and new bytes | `0x1A7AF8[id]`, `0x1A7B30[id]` | 1 while bound; cleared around `Save_Serialize` |
| Mod flags (lock-on, shock, acid) | table indexed by id (`include/weapons.h`, address unknown) | Copy per weapon once the table is found |
| Fire cooldown and charge | held moby pvars, `g_charge_weapon_*` globals | Never swap mid-fire: only swap while the proxy is not in hand |
| Held model and animation | hero slot 0 at hero `+0x1220`, class at record `+0x14` | Swap only through a native unequip and equip |
| Projectiles in flight | shot mobys tagged with the gun at `+0xB8` | Attribute by shot serial (`on_weapon_fire`), not by id |
| HUD icon cache | HUD cache, `0x255170` on v1.01 (EQS `kHudCache`) | Rewrite on bind; EQS already validates it |

### Why two hand proxies

With one proxy, switching custom weapon A to custom weapon B leaves the hero's hand on the same id. The game sees no change, so `Item_Equip` may not run the holster and draw animations, the HUD keeps A's cached icon and ammo, and A's shots still in flight carry the same id as B's. With two proxies the framework ping-pongs: B binds to the proxy not in hand, and the switch is an ordinary native switch between two different ids. A third proxy adds little for the hand. Display proxies matter only to wheels (see EQS integration).

### Does the engine need to believe the proxy is owned?

Only while it is bound. Equip and the native wheel reject unowned ids (EQS's `is_owned` filter mirrors this), so the owned byte must be 1 then. Leaving it at 1 permanently would leak the proxy into the native save (block 10), completion counts, ammo drops and the vendor. So the framework never calls `Item_Give` for a proxy (that would also insert it in the 32-entry order list), writes the owned byte directly on bind, and restores vanilla bytes around `Save_Serialize`, as that hook's SDK comment asks (`rac2.h`).

### Swap protocol

A proxy changes passenger only when it is not in the hero's hand, no menu is mid-commit, and no shot fired from it is still alive (or a timeout of a few seconds has passed). The steps: read back ammo and XP into the old passenger's registry record; install the new passenger's record rows into the level's table (`weapon_record` gives the address); write version row, ammo, XP 0, owned 1 and the HUD icon; then let the native equip run.

## Flows

### Registration

1. At its `openrac_mod_load`, a weapon mod finds the framework's service (manifest `requires: ["openrac-weapons"]` guarantees load order) and calls `register` with a definition whose id starts with the mod's own id, such as `plasma-lance/lance`.
2. The framework validates every field (ranges, finite floats, the presentation id is a stock weapon on this release, the id prefix matches the caller's mod id) and copies the definition and strings. It returns a handle valid until the game ends.
3. Registration closes at `on_mods_loaded`. The framework then loads its save sidecar, matches saved records to registered ids, keeps unmatched records dormant, and bumps its revision so UIs refresh.

### Selection and switching

1. A UI (EQS, the pause grid, a hotkey mod) calls `select(handle)`, or the player picks a proxy id in a native menu while it carries a weapon.
2. The framework checks it is owned, unlocked, has ammo or allows dry fire, and that the hero can switch (not in a vehicle, cutscene or menu commit).
3. It picks the hand proxy that is **not** in the hero's hand, runs the swap protocol on it, and calls the game's `Item_Equip` (`func_002AD860`) with that proxy id.
4. The hero's update applies the request (`ApplyHeroEquipmentRequest`), plays the holster and draw animations and spawns the presentation weapon's held moby. The framework swaps the held model for the mod's mesh, if it has one.
5. On the next tick the framework confirms hero slot 0 holds the proxy, marks the weapon equipped, calls `on_equip`, and bumps the revision.
6. Switching to a vanilla weapon or the wrench is an ordinary native switch. When the proxy leaves the hand, the framework calls `on_holster`, reads back ammo and XP, and starts the proxy's quiet period before it can take another passenger.

### Native id allocation

1. At load the framework reads its per-release proxy table (stage 1's output) and refuses to run custom weapons on a release with fewer than two verified ids.
2. A proxy is **Free**, **Bound** (has a passenger, owned byte 1), **InHand**, or **Quiet** (just left the hand; waits for its shots to end or a timeout).
3. Free and Bound proxies can be rebound; InHand and Quiet cannot.
4. At level load every Bound proxy's records are reinstalled before the first tick; at save every proxy's bytes are restored to vanilla around `Save_Serialize` and put back after.
5. At death or respawn the framework checks hero slot 0 again and repairs the HUD icon and ammo, the step where Revolverator still shows bugs.

## Public API specification

The framework offers two OpenRAC services (SDK 1.42 `service_provide`), because weapon mods and UIs need different things. Both are plain C tables whose first member is `size`, so they grow at the end without breaking callers (`sdk/docs/mods-together.md`). Neither table exposes a guest address or a native id.

| Service | Used by | Purpose |
|---|---|---|
| `openrac-weapons/registry` v1 | Weapon mods | Register weapons, grant them, change ammo, read state |
| `openrac-weapons/catalog` v1 | EQS and other UIs | List weapons, read display state, select, observe changes |

### Registry service (weapon mods)

```c
/* openrac_weapons.h, shipped by the framework */
typedef int32_t orw_handle;                     /* > 0; stable for the session only */

typedef struct orw_version {                    /* one upgrade level */
    uint32_t size;
    float damage, shots_per_second, shot_speed; /* written into the proxy's record (+0x70, +0x54, +0x50) */
    int32_t capacity;                           /* ammo at this level; 0 = endless */
    int32_t xp_to_next;                         /* 0 = last level */
    int32_t mega;                               /* 1 = bought at the vendor, not earned */
    int32_t price;                              /* bolts, for a bought level */
} orw_version;

typedef struct orw_unlock {
    uint32_t kind;     /* ORW_UNLOCK_GRANT_ONLY, _VENDOR, _PLANET, _STORY_FLAG, _CALLBACK */
    int32_t  value;    /* planet number or flag index */
    int (*test)(void* user);                    /* for _CALLBACK */
} orw_unlock;

typedef struct orw_ctx {                        /* what a callback sees */
    uint32_t size;
    orw_handle weapon;
    int32_t version, ammo, capacity;
    float aim_origin[3], aim_direction[3];
    int32_t gun_moby_slot;                      /* the held moby, for moby_spawn_live owner */
    uint32_t buttons_held, buttons_pressed;
    float seconds;                              /* tick length: 1/50 PAL, 1/60 NTSC-U */
} orw_ctx;

typedef struct orw_weapon_def {
    uint32_t size;
    const char* id;                /* "<mod-id>/<name>", [a-z0-9-_/], up to 63 chars */
    const char* name;              /* up to 40 printable ASCII */
    const char* description;       /* up to 240 */
    const char* icon_png;          /* mod-relative; 0 = presentation's icon */
    const char* held_mesh_glb;     /* mod-relative; 0 = presentation's model */
    int32_t presentation;          /* stock weapon id: pose, animations, default look */
    uint32_t behaviour;            /* ORW_RESKIN (stock fire, custom stats) or ORW_CALLBACK */
    int32_t starting_ammo;
    int32_t ammo_per_shot;
    float cooldown_seconds;        /* converted per release */
    uint32_t fire_mode;            /* ORW_FIRE_PRESS, ORW_FIRE_HOLD, ORW_FIRE_CHARGE */
    const orw_version* versions; int32_t version_count;   /* 1 to 8 */
    orw_unlock unlock;
    int32_t weapon_price, ammo_price;   /* 0 = not sold */
    uint32_t flags;                /* ORW_NO_VENDOR, ORW_EXTERNAL_AMMO, ORW_NO_HELD_MODEL, ORW_NOT_IN_COMPLETION */
    /* callbacks; all on the game thread, all optional except fire for ORW_CALLBACK */
    int  (*fire)(void* user, const orw_ctx*);        /* non-zero: a shot was made, ammo is spent */
    void (*update)(void* user, const orw_ctx*);      /* every tick while in hand */
    void (*on_equip)(void* user, const orw_ctx*);
    void (*on_holster)(void* user, const orw_ctx*);
    void (*on_version)(void* user, const orw_ctx*);  /* reached a new level */
    void (*on_shot_end)(void* user, const openrac_shot_end*);
    void* user;
} orw_weapon_def;

typedef struct orw_state {
    uint32_t size;
    uint32_t flags;               /* ORW_OWNED, ORW_UNLOCKED, ORW_IN_HAND, ORW_NEW */
    int32_t ammo, capacity, version, xp, xp_to_next;
} orw_state;

typedef struct openrac_weapons_registry_v1 {
    uint32_t size;
    uint32_t framework_version;   /* semver packed 0xMMmmpp */
    orw_handle (*register_weapon)(openrac_mod* caller, const orw_weapon_def* def);  /* load only */
    int (*grant)(openrac_mod* caller, orw_handle w, int equip_now);
    int (*revoke)(openrac_mod* caller, orw_handle w);
    int (*add_ammo)(openrac_mod* caller, orw_handle w, int32_t delta, int32_t* leftover);
    int (*set_version)(openrac_mod* caller, orw_handle w, int32_t version);
    int (*state)(orw_handle w, orw_state* out);
    orw_handle (*find)(const char* id);
    int (*mod_data_set)(openrac_mod* caller, orw_handle w, const void* bytes, uint32_t size); /* up to 256 bytes per weapon, saved */
    int (*mod_data_get)(orw_handle w, void* out, uint32_t size);
} openrac_weapons_registry_v1;
```

Return codes reuse OpenRAC's: `OPENRAC_OK`, `OPENRAC_E_UNKNOWN` (bad field, wrong phase), `OPENRAC_E_TAKEN` (id registered), `OPENRAC_E_TOO_LATE` (after `on_mods_loaded`). A caller may only grant, revoke or change its own weapons.

### Catalog service (UIs)

```c
typedef struct orw_entry {
    uint32_t size;
    orw_handle weapon;
    char id[64]; char name[41];
    uint32_t flags;                 /* ORW_OWNED, ORW_UNLOCKED, ORW_IN_HAND, ORW_NEW, ORW_EMPTY, ORW_SELECTABLE */
    int32_t ammo, capacity, version;
    uint32_t icon_texture;          /* port texture handle for overlay drawing (image/image_quad) */
    int32_t native_icon;            /* HUD icon id usable in the native wheel's cache; -1 = none */
    uint32_t revision;              /* this entry's last change */
} orw_entry;

typedef void (*orw_change_fn)(void* user, orw_handle w, uint32_t what);  /* ORW_CHANGED_ADDED, _OWNED, _AMMO, _VERSION, _SELECTED, _AVAILABLE */

typedef struct openrac_weapons_catalog_v1 {
    uint32_t size;
    uint32_t (*revision)(void);                               /* bumps on any change */
    int32_t  (*count)(void);
    int (*entry_at)(int32_t index, orw_entry* out);           /* registration order */
    int (*entry)(orw_handle w, orw_entry* out);
    orw_handle (*find)(const char* id);
    orw_handle (*in_hand)(void);                              /* 0 when a vanilla item is in hand */
    int (*select)(openrac_mod* caller, orw_handle w);         /* request; result arrives as _SELECTED */
    int (*present)(openrac_mod* caller, orw_handle w, int32_t* native_id_out);  /* see EQS integration */
    int (*unpresent)(openrac_mod* caller);
    orw_handle (*passenger_of)(int32_t native_id);            /* which custom weapon a proxy id carries now */
    int (*watch)(openrac_mod* caller, orw_change_fn fn, void* user);
} openrac_weapons_catalog_v1;
```

### C++ wrapper

A header-only wrapper (`openrac/weapons.hpp`) turns the tables into `openrac::weapons::Weapon` with a builder, lambdas for callbacks and RAII for `present`. Mods that prefer it never touch the C tables.

## C++ examples

These use the proposed wrapper `openrac/weapons.hpp` over the services above, plus calls that exist in the SDK today (`OPENRAC_MOD_CPP`, `mod.on_mods_loaded`, `mod.moby_spawn_live`, `mod.moby_hit`, `mod.on_moby_hit`, all in `sdk/include/openrac/mod.hpp`). Native item ids such as `kLancer` are placeholders: RaC2's item numbering is not the gadget enum in `include/gadgets.h`, and the table of item ids to names is a stage 1 output.

### Manifest of a weapon mod

```json
{
  "id": "acme-arsenal",
  "version": "1.0.0",
  "games": ["rac2"],
  "requires": ["openrac-weapons"],
  "load": { "after": ["openrac-weapons"] },
  "category": "gameplay"
}
```

`requires` makes a missing framework a load error with a clear message instead of a silent no-op. A weapon mod never names EQS.

### Example 1: a reskin with its own stats

The gun fires like the stock presentation weapon (its moby update does the work), but the proxy record carries this weapon's damage, rate and capacity, and the framework keeps its own ammo, XP and level.

```cpp
#include <openrac/mod.hpp>
#include <openrac/weapons.hpp>   // proposed: the framework's header

namespace orw = openrac::weapons;

static const orw_version kLevels[] = {
    //  size, damage, shots/s, speed, capacity, xp_to_next, mega, price
    { sizeof(orw_version), 40.f, 4.f, 2.5f, 60, 1200, 0, 0 },
    { sizeof(orw_version), 55.f, 5.f, 2.5f, 80, 2600, 0, 0 },
    { sizeof(orw_version), 70.f, 6.f, 3.0f, 100, 0,  1, 60000 },  // bought at the vendor
};

static void load(openrac::Mod& mod) {
    orw::Registry& weapons = orw::Registry::require(mod);   // throws if the framework is absent or too old

    weapons.add(orw::Weapon("acme-arsenal/ion-lancer")
        .name("Ion Lancer")
        .description("A Lancer that overcharges its bolts.")
        .icon("assets/ion_lancer.png")          // optional; else the presentation's icon
        .presentation(orw::kLancer)             // pose, animations, held model, fire behaviour
        .reskin()                               // ORW_RESKIN
        .starting_ammo(60)
        .versions(kLevels)
        .unlock_at_vendor(/*planet*/ 3)
        .price(25000, /*ammo*/ 4));
}

OPENRAC_MOD_CPP("acme-arsenal", "1.0.0", load)
```

Registration happens in `load`, because the registry closes at `on_mods_loaded` (see Flows). That works with today's SDK: `mod.service<T>()` during load sees the mods loaded before this one (`mod.hpp`, around line 2592), and `load.after` puts the framework first. The wrapper's `require` is `mod.service<openrac_weapons_registry_v1>("openrac-weapons/registry", 1)` plus a size check and a clear error.

### Example 2: a weapon with its own behaviour

The framework calls `fire` on the trigger instead of the presentation's own shot; the mod spawns a live shot the game runs itself and adds splash damage on impact.

```cpp
#include <openrac/mod.hpp>
#include <openrac/weapons.hpp>

namespace orw = openrac::weapons;

struct Saved { std::uint32_t version = 1; std::uint32_t kills = 0; };   // up to 256 bytes, saved by the framework

static openrac::Mod* g_mod;
static orw::Handle g_arc;
static Saved g_saved;
static int g_charge;          // ticks held; not saved

constexpr int kShotClass = 3329;  // Seeker Gun shot; one of the spawns port/game/rac2/host/weapon_shots.c wraps

static int fire(void*, const orw_ctx* c) {
    if (c->buttons_held & orw::kFireButton) { ++g_charge; return 0; }  // ORW_FIRE_CHARGE: release fires
    const float speed = 1.5f + 0.05f * std::min(g_charge, 30);
    const float vel[3] = { c->aim_direction[0] * speed, c->aim_direction[1] * speed, c->aim_direction[2] * speed };
    g_charge = 0;
    const int slot = g_mod->moby_spawn_live(kShotClass, c->aim_origin, vel,
                                            /*owner*/ -1, /*target*/ -1, /*item*/ -1);
    return slot >= 0;          // non-zero: the framework spends ammo_per_shot
}

static void on_shot_end(void*, const openrac_shot_end* end) {
    openrac_hit hit{};
    hit.victim = -1;           // area hit around the impact, per moby_hit's rules
    hit.attacker = end->slot;
    hit.damage = 30.f;
    std::copy(end->position, end->position + 3, hit.position);
    g_mod->moby_hit(hit);
}

static void on_equip(void*, const orw_ctx*) {
    orw::Registry::get().mod_data(g_arc, g_saved);   // restore per-weapon data
}

static void load(openrac::Mod& mod) {
    g_mod = &mod;
    orw::Registry& weapons = orw::Registry::require(mod);

    g_arc = weapons.add(orw::Weapon("acme-arsenal/arc-caster")
        .name("Arc Caster")
        .presentation(orw::kBlitzGun)
        .behaviour(orw::Callback)
        .fire_mode(orw::FireCharge)
        .starting_ammo(20).ammo_per_shot(1).cooldown(0.4f)
        .versions({ { 30.f, 1.f, 1.5f, 20, 900 }, { 45.f, 1.f, 1.8f, 30, 0 } })
        .unlock_when([] { return orw::story_flag(0x41); })   // callback unlock; checked on level load
        .no_vendor()
        .on_fire(fire)
        .on_shot_end(on_shot_end)
        .on_equip(on_equip)
        .on_version([](const orw_ctx* c) { /* e.g. switch shot class at level 2 */ }));
}

OPENRAC_MOD_CPP("acme-arsenal-arc", "1.0.0", load)
```

Things the example relies on that are not proven yet: that `moby_spawn_live` with `item = -1` credits the proxy that is in hand (it should, as the proxy is the real equipped id), that `on_shot_end` is reported for shots spawned this way, and that a stock shot class exists on every level. `mod.on_moby_hit` can only be set by one mod per game (it throws otherwise), so the framework must not take it; weapons that need it share it through the framework later, which is an open point.

### Example 3: granting from gameplay code

```cpp
// e.g. from a quest mod, after a boss dies
auto& weapons = orw::Registry::get();
if (auto arc = weapons.find("acme-arsenal/arc-caster")) {
    weapons.grant(arc, /*equip_now*/ true);   // only the owning mod may grant; others get OPENRAC_E_UNKNOWN
    weapons.add_ammo(arc, 10);
}
```

A weapon is addressed by its string id across mods, never by native id or handle, so a quest mod can ask for a weapon that may not be installed and simply get nothing back.

## EQS integration

The contract is one-way: EQS (or any wheel) depends on the catalog service if it is there; the framework never looks for EQS. EQS already works this way with Weapon Wheel Pause: it asks for `weapon-wheel-pause/eqs-wheel-owner` in `on_mods_loaded` and carries on without it (`src/mod.cpp` lines 564 to 576 in EQS 2.0.2). The catalog would be found the same way.

### How EQS works today (2.0.2, read from source)

- Pages 2 to 8 are EQS's own; page 1 is the game's 8 quick select slots (`kNativeSlots`).
- To show page N, EQS writes that page's native ids into the 8 native slots and the HUD cache (`project`, `src/rac2.cpp` line 867), and puts the real ones back when the wheel closes (`restore`).
- The game then does the selection itself. On commit EQS only reads which slot was chosen (`kWheelClosedSelection`, `0x1B1900` on v1.01) for logging (`src/rac2.cpp` around line 599). The equip is the game's own `Item_Equip` of the projected id.
- Every slot must hold an owned id from 0 to 55 whose record has an icon other than 0 or `0xEA7E` (`valid_game_slots`, line 422). Pages are saved as native ids per save slot (`SlotStore`).

So EQS already relies on one fact the framework also relies on: a native id whose record and owned byte look right is accepted by the wheel and equipped by the game. That is the hinge of the integration.

### What EQS reads

Everything comes from `openrac_weapons_catalog_v1`, never from item records or ammo arrays:

| EQS needs | Catalog source |
|---|---|
| Unique id | `orw_entry.id` (string, stable across sessions), `orw_entry.weapon` (handle, this session) |
| Name | `orw_entry.name` |
| Icon | `native_icon` for the native wheel, `icon_texture` for an overlay |
| Ammo, max ammo | `ammo`, `capacity` |
| Available, unlocked | `flags & ORW_OWNED`, `ORW_UNLOCKED`, `ORW_SELECTABLE` |
| Selected | `flags & ORW_IN_HAND`, or `in_hand()` |
| What a native id holds now | `passenger_of(native_id)` |

### Slots that hold custom weapons

EQS pages become a list of tagged slots: a native id (as today) or a custom weapon's string id. Proposed storage: a new sidecar file next to the current ones (for example `rac2-slot<N>-page<P>.v3`), written only when a page holds a custom slot, so EQS 2.0.2 files keep loading unchanged and a downgrade loses only the custom slots. Page 1 stays native-only, because the game saves it in its own save. A string id that is not registered at load is kept and shown as empty, so reinstalling the weapon mod brings the slot back.

### Showing a page

Before projecting a page with custom slots, EQS asks the framework for a native id to stand in for each one:

1. EQS calls `present(handle, &native_id)` for each custom slot. The framework binds a free display proxy to that weapon (writes its record, icon, ammo and owned byte, as for the hand) and returns the proxy's id.
2. EQS projects that id like any native id. `valid_game_slots` and the icon check pass, because the proxy is owned and its record has the presentation's icon. The native wheel draws the icon and reads ammo by id, which now shows the custom weapon's numbers.
3. When the wheel closes, EQS calls `unpresent()`; the framework puts the display proxies back to vanilla, except the one the game just equipped.

### Selection hand-back

On commit EQS reads `kWheelClosedSelection`, maps the slot to its handle and calls `select(handle)`. The framework handles the native side: it hooks `Item_Equip`, so when the game equips a display proxy it sees the passenger, moves the weapon into the hand proxy that is not in hand, and finishes the switch (the selection flow in Flows). A `select` from EQS and the game's own equip of the same proxy within the commit window count as one request. If the hook sees a proxy equip with no passenger (a stale slot), it refuses the equip, which leaves the old weapon in hand.

EQS keeps passing native ids for vanilla slots and does nothing new for them, so vanilla weapons behave as today.

### The limit this creates, and the options

Each custom slot on the page being shown needs its own proxy for the length of the wheel, so the number of custom weapons visible on one page is limited by the number of verified proxy ids minus the two hand proxies. If stage 1 confirms all seven candidates, that is up to 5 custom slots on a page; with only 3 ids it is 1.

| Option | How | Cost |
|---|---|---|
| A. Display proxies (recommended first) | As above | Custom slots per page capped by the pool; needs no rendering work in EQS |
| B. One carrier plus an overlay | Every custom slot projects the same proxy; EQS draws icon and ammo itself over the wheel and selects by slot index | Needs an answer to whether the native wheel accepts one id in several slots (unknown); EQS must draw icons and ammo text in the native style |
| C. Overlay page | For pages that are all custom, EQS draws its own wheel and never projects | The largest change to EQS; loses native feel |

A and B can coexist: EQS uses display proxies while they last and falls back to B for the rest.

### Inventory scanning and the compat API

- A bound proxy has its owned byte set, so EQS's `sync_inventory` would take it for a newly owned vanilla item. With the catalog present, EQS must skip any id where `passenger_of(id)` is not 0. This is the one place where EQS must change even to stay correct with custom weapons in play.
- EQS's compat API v1 (`get_slots`) promises native ids, and its documentation tells other mods never to write custom keys into native tables. A custom slot should report 0 there, and a new v2 query could add the string id. Revolverator reads v1 and would keep working.

### Change notifications

EQS registers one `watch` callback and keeps reading `revision()` as a cheap check each frame. Events: added (registration closed, entry present), owned or revoked, ammo, version, availability (unlock) and selected. EQS can mirror its own rule for new items: a weapon that becomes owned is appended to the first page with a free slot, as `Item_Give` does now.

### What the framework does not do

No rendering, no pages, no slot storage, no input. It does not know how many wheels exist. Two wheels presenting at once is serialised by the framework: `present` from a second caller while another holds display proxies returns `OPENRAC_E_TAKEN`.

## Compatibility and coexistence

| Case | What happens | Confidence |
|---|---|---|
| Existing RaC2 weapon mods that use `on_weapon_fire`, `weapon_look`, `weapon_record` on stock ids | Unchanged. They never see proxy ids unless they loop over all 56 ids; a mod that restyles every id (`weapon_look` for 0..63) would also restyle a proxy while bound. The framework reports a warning at `on_mods_loaded` when another mod has a look on a proxy id. | High for the first part; detection of the second needs a port query that does not exist |
| Replacement mods that edit a stock weapon's record (stats, model) | Unaffected, as long as they do not edit a proxy id's record. A mod that edits a proxy record conflicts outright; the framework refuses to use a proxy id whose record differs from the disc's at level load and logs which. | Medium: the check is cheap, the list of candidate ids is not final |
| Revolverator and other RaC1 work | Separate game. RaC1 already has `rac1_weapon_register` in the port; this design is for RaC2 and does not touch it. | High |
| EQS absent | Weapons are still granted, equipped and switched through the framework. Without any wheel, a custom weapon is reachable by a framework hotkey cycle (optional, off by default) or by the mod calling `select`. The native quick select's page 1 can hold a hand proxy only while it is bound, so the framework never writes proxies into page 1. | High |
| EQS present, framework absent | EQS 2.0.2 behaviour exactly; the catalog lookup returns null. | High |
| EQS older than the integration, framework present | EQS's `sync_inventory` may add a bound hand proxy as a vanilla item. The framework writes the vanilla owned byte back as soon as the weapon leaves the hand, so the slot shows empty next time; the risk is one wrong slot entry. | Medium; needs a test |
| A weapon mod removed between sessions | Its save records stay dormant in the framework's sidecar; slots in EQS that name it show empty; nothing is written to native tables for it. Reinstalling brings it back with ammo and level. | High |
| Two mods register the same string id | The second `register_weapon` returns `OPENRAC_E_TAKEN` and the log names both mods. Ids carry the mod id as a prefix, so this only happens with a copied mod or a deliberate override. | High |
| More custom weapons than proxies | Unlimited registration. Only two are "live" (hand) plus display proxies during the wheel; the rest exist only in the framework's state. | High, given the swap works (stage 2) |
| Two frameworks (someone ships a second one) | They would fight over the same spare ids. Mitigation: the framework publishes the ids it leases through the catalog, and a convention in the SDK docs that spare RaC2 item ids belong to `openrac-weapons`. | Low: a social rule, not a technical guarantee |

### Versioning

- Services follow the SDK 1.42 rule: a table grows only at the end, its `size` says how much a caller may use, and a breaking change is a new service version (`registry` v2) offered alongside v1 for at least one major release.
- `orw_weapon_def` and `orw_entry` carry `size` the same way, so older mods keep registering after fields are added.
- The sidecar has its own format version and is read by every later version. Unknown fields are kept when rewriting, so a downgrade then upgrade loses nothing.
- `framework_version` lets a weapon mod require a minimum for a feature (for example vendor pages) without a manifest change.

## Multiplayer and saves

### Saves

The game's save must never contain a custom weapon, so that a save stays loadable with every mod removed.

1. The framework hooks `Save_Serialize`. Before calling the original it puts every proxy id back to its vanilla bytes (ammo, version row, XP, owned, new) and, if a proxy is in hand, writes the presentation's vanilla state for that id. This is the rule `rac2.h` already states for inventory substitutions. After the original returns it puts the bound state back.
2. Its own state goes in its `save_data_set` sidecar (`<save>.moddata`, 64 KB per mod). Proposed layout: a header (format version, registry hash), then one record per weapon ever seen in this save: string id, owned/new flags, ammo, version, XP, the owning mod's 256 bytes, and which weapon was in hand.
3. On load, records are matched by string id. Unknown ids stay dormant and are written back unchanged. If the save was made with a custom weapon in hand, the framework re-binds it after the level loads (the reinstall step in Flows).
4. What the game saved for the proxy ids is whatever vanilla had (normally unowned). So a save made with mods and loaded without them shows the player holding the presentation's stock weapon only if they owned it; otherwise the game's own fallback applies. This needs a test in stage 1.

Risk: anything else that writes those ids' bytes in the save (a cheat or randomiser mod) breaks the "proxy is vanilla in the save" rule. The framework checks at level load that a free proxy reads as unowned and logs otherwise.

### Multiplayer

OpenRAC's party model decides most of this already. A mod's manifest `multiplayer` field defaults to `gameplay`, meaning "every game of a party must have the same version and settings" (`sdk/docs/manifest.md`). Both the framework and every weapon mod are `gameplay` mods, so a party with a missing or different weapon mod does not start. That covers mismatched installs without any framework code.

What the framework adds:

| Concern | Design |
|---|---|
| Registration consistency | Registration order alone is not enough (load order can differ with the same mods). The framework sorts weapons by string id after `on_mods_loaded` and publishes a hash of (id, version count, flags) as its party rules (`party_rules_publish`, up to 1024 bytes). A mismatch is reported by name. |
| Proxy mapping | Each machine leases proxies on its own, so proxy id 33 may carry different weapons on two machines. Nothing that crosses the network may use a proxy id. |
| Shots | The port relays a hero's shots as `openrac_shot.item`, a native id (`openrac_mod.h`, around line 1041). For a custom weapon that is a proxy id. The framework must translate: it publishes `passenger_of` so a relay hook can replace the item with the weapon's sorted index, and the receiving side spawns the shot as its own figure's, with the custom look. This needs a hook in the port's relay that does not exist yet. |
| Selection state | Which weapon each player holds is local and is sent as the sorted index on change, so others draw the right held model. |
| Ammo and level | Each player's own, like vanilla. Kept per player and per save, never shared. |
| Availability | Unlocks are per save, so per player. Host party rules could force "all custom weapons unlocked" as a setting with `"multiplayer": "host"`. |

RaC2's multiplayer support in the port is the part I know least about: I found the RaC2 shot capture (`port/game/rac2/host/weapon_shots.c`) but no RaC2 notes on co-op. Stage 7 is therefore last and depends on how far RaC2 parties have got by then.

## Challenging the design: alternatives and trade-offs

The design rests on one bet: that the game will run a spare item id as a weapon when its per-level record is a copy of a real weapon's, and that the id's bytes can be swapped while it is not in hand. Nothing in the source contradicts that bet, but nothing proves it either. These are the places it could be wrong, and what each alternative costs.

### Where the framework lives

| Option | For | Against |
|---|---|---|
| **A base mod, ****`openrac-weapons`**** (recommended first)** | Ships without waiting on the port; uses only today's SDK (services, hooks, `weapon_record`, `save_data_set`); can be thrown away if stage 1 fails | Must write item records through raw memory on every level load; cannot hook the port's shot relay for multiplayer; a second framework could appear |
| A port API, like RaC1's `rac1_weapon_register` | One owner of spare ids by construction; can reach host code (records, relay, HUD) directly; matches the RaC1 precedent in `mod_weapon_native.inc` | Slower to change; needs upstream review; locks in an API before stage 1 has proven anything |

The recommended path is both, in order: prove it as a base mod, then upstream the parts that need host access (record install, relay translation) once the API has settled. The service names stay the same either way, so weapon mods and EQS do not notice the move.

### One proxy, two, or a pool

| Option | For | Against |
|---|---|---|
| One proxy for every custom weapon (Revolverator's model) | Needs just one verified id | Switching between two custom weapons means changing the record of the id in hand; Revolverator's known bugs (wrong icon and capacity after respawn) are this class of problem |
| **Two hand proxies (recommended)** | Every switch goes from one id to a different id, which is what the game is built for | Needs two verified ids |
| A proxy per weapon, no swapping | Simplest at runtime; nothing is ever swapped | Caps custom weapons at the number of spare ids (7 candidates at best) |

Two plus display proxies is the middle: unlimited weapons, real id changes on every switch.

### Natively equipped versus a callback-only weapon

A much simpler framework could leave the stock weapon in hand and fake everything: draw a custom model over it, swallow the stock fire through `on_weapon_fire`, fire through `moby_spawn_live`. No spare ids at all. It loses the native wheel, the native HUD ammo and the vendor, and the held weapon is the stock one with a costume. It is the right fallback if stage 1 finds no safe spare id, and it is worth keeping in mind for weapons that are really "modes" of a stock weapon.

### Wheel display: native projection versus overlay

Display proxies reuse the native wheel exactly, which is why they come first. An overlay (option B or C in EQS integration) removes the cap on custom slots per page but asks EQS to draw icons and ammo in the native style. The framework supports both because it exposes `icon_texture` and `native_icon` side by side.

### String ids versus numeric ids

Numeric ids are smaller in saves and on the wire, but two mods would have to agree on numbers. String ids namespaced by mod id cannot collide by accident, survive mods being added or removed, and are only turned into numbers (sorted index) for the network, where both sides already have the same mods.

### Registration closing at on_mods_loaded

Closing registration makes the sorted index, the party hash and the EQS catalog stable for the whole session. The cost is that a mod cannot add a weapon mid-game. That matches how OpenRAC loads mods (once at start), so nothing is lost today.

## Implementation roadmap

Stages follow your priorities. Each one ends with a go or no-go: stages 1 and 2 can each end the project in its current form, and the fallback for each is named.

### Stage 1: confirm borrowed id safety (PAL, NTSC-U, NTSC-U v2)

- **Work:** dump the item record table for ids 1, 11, 15, 33, 35, 40, 52 from every level program on all three discs (boot `0x239BA0` on v1.01, the L00 group at `0x262570`, PAL and v2 offsets from the symbol maps). Trace the all-id loops (`Hero_UpdateCollectionProgress`, `PickLowAmmoWeaponForDrop`, `level_validate_item_list`, `Vendor_BuildList`) for what they do with an owned spare id. Then a throwaway test mod: copy a stock record into one candidate, set owned, equip it through `Item_Equip`, fire, switch away, save, load, die, change level.
- **Exit:** at least two ids that pass on all three releases, with their record contents recorded in this doc.
- **Depends on:** disc images; nothing else.
- **Risks:** a candidate is used by a loop the grep cannot see (indirect index); an id's record is absent on some levels and the level program rejects it; the HUD icon or held model is looked up through a per-id table outside the record. **Fallback:** the callback-only model in Alternatives.

### Stage 2: prove several virtual weapons can share a borrowed id

- **Work:** the same test mod with two custom weapons on two hand proxies: swap record, ammo, version row, XP between switches; check cooldown, held model, projectiles in flight, HUD ammo and the quick select icon after each switch, after respawn and after a level change (Revolverator's failure cases).
- **Exit:** a scripted switching run (for example 200 switches with firing between) with no stale icon, ammo or model, on all three releases.
- **Depends on:** stage 1.
- **Risks:** the engine caches record fields when a weapon is equipped (cooldown, model handle) and does not re-read them; projectiles keep a pointer to the record. **Fallback:** a proxy per weapon (a fixed cap of custom weapons).

### Stage 3: core registration and management

- **Work:** the `openrac-weapons` base mod: registry, proxy pool and lease states, swap engine, `Item_Equip` hook, level-load reinstall, respawn repair, `Save_Serialize` guard.
- **Exit:** weapons registered from a second test mod can be granted, selected by code and switched, and nothing leaks into the game's save.
- **Depends on:** stage 2.
- **Risks:** hooks shared with other mods (`Item_Equip`, `Save_Serialize`) run in an order that matters; the SDK has no caller-identity query, so per-mod rights rely on the `openrac_mod*` the caller passes.

### Stage 4: public API

- **Work:** freeze `registry` v1 and `catalog` v1 tables, the C++ wrapper `openrac/weapons.hpp`, docs and the examples above built as real mods.
- **Exit:** two independent weapon mods coexist with no shared code.
- **Depends on:** stage 3.
- **Risks:** freezing too early; mitigate by keeping the services at `0.x` (documented as unstable) until stage 5 has used them.

### Stage 5: EQS integration

- **Work in EQS:** catalog discovery, tagged slots and the new sidecar file, `present`/`select`/`unpresent` around projection, skipping proxy ids in `sync_inventory`, compat API v2.
- **Work in the framework:** display proxies, commit-window reconciliation in the `Item_Equip` hook.
- **Exit:** a mixed page of vanilla and custom weapons on all three releases; EQS without the framework unchanged; the framework without EQS unchanged.
- **Depends on:** stages 3 and 4, and the pool size from stage 1.
- **Risks:** the commit timing (EQS keeps the projection across frames until the game commits, `src/rac2.cpp` around line 590); duplicate ids in native slots (needed for overlay option B) are untested.

### Stage 6: ammo, upgrades, saves, vendor

- **Work:** per-weapon ammo and pickups (`Weapon_TakeAmmo`, `weapon_add_ammo`), XP and level-up (`Weapon_LevelUp`, `Item_Upgrade`), the sidecar format, vendor rows (`Vendor_BuildList`, `Vendor_Price`, `Vendor_DrawList`, `Vendor_Preview`) and text (`Text_ById`, 8 slots).
- **Exit:** a custom weapon bought, levelled to its last version, saved, reloaded with and without the mod.
- **Depends on:** stage 3; vendor depends on the vendor list having room (64 rows).
- **Risks:** version rows may need to be rewritten in place because a proxy's chain may have one row; ammo crates pick a weapon through `PickLowAmmoWeaponForDrop`, which reads the ammo array by id and could pick a proxy.

### Stage 7: multiplayer

- **Work:** party rules hash, shot relay translation (needs a port change), held-weapon sync.
- **Exit:** two players with the same mods see each other's custom weapons and shots.
- **Depends on:** stage 3 and the state of RaC2 parties in the port.
- **Risks:** the relay change has to land upstream; RaC2 co-op itself may not be ready.

## Confirmed facts, assumptions and open questions

### Confirmed from source

- RaC2 has 56 item ids (0 to 55), with per-id arrays for the version row, ammo, XP, owned and new flags at fixed addresses in resident memory (v1.01 `0x139568`, `0x139688`, `0x139868`, `0x1A7AF8`, `0x1A7B30`; PAL +0x80; v2 owned +8).
- Item records (0xE0 bytes, linked versions at +0x4A/+0x4C) live in each level's program and are reloaded on every level load.
- The inventory order list stores ids in 6 bits, so any id must stay under 64; the quick select has 8 slots.
- Ids 6, 47 and 48 have other uses (story grant flags, seller flags); id 34 is the throw weapon; ids 1, 11, 15, 33, 35, 40, 52 have no constant-index references anywhere in the 100% matched decomp.
- The SDK offers everything stage 3 needs as a base mod: named hooks for give, equip, ammo, level-up, vendor, text and save; `weapon_record`, `moby_spawn_live`, `on_shot_end`, `moby_hit`; services with `on_mods_loaded`; a 64 KB save sidecar.
- EQS 2.0.2 shows extra pages by writing native ids into the 8 quick select slots and the HUD cache, and lets the game equip; it filters by owned byte and icon.
- `on_moby_hit` can only be held by one mod.
- A `gameplay` mod must match across a party, so mismatched weapon mods block the party.

### Assumptions (the design depends on these; none is proven)

- A spare id whose record is a copy of a real weapon's will be equipped, drawn, fired and saved like that weapon. (Stage 1.)
- Rewriting a proxy's record and per-id bytes while it is not in hand is picked up on the next equip, with nothing cached from the previous passenger. (Stage 2.)
- `Item_Equip` (func_002AD860) is the single path every equip takes, including the quick select commit, so one hook can see all switches.
- The HUD icon and the held model are found through the record (+0x3C icon, +0x14 class), not through a table indexed by item id elsewhere.
- Shots spawned with `moby_spawn_live` while a proxy is in hand are credited to the proxy and reported to `on_shot_end`.
- A save made while a proxy is in hand, with the proxy's bytes restored to vanilla during `Save_Serialize`, loads cleanly without the framework.

### Open reverse-engineering questions

1. What do the item records of the seven candidate ids contain on each level of each release (exists flag, equip mode, class, icon)? Are any of them filled in on some levels only?
2. What do `level_validate_item_list` and `Hero_UpdateCollectionProgress` do with an owned id whose record is a weapon copy? Does a proxy count toward weapon totals or skill points?
3. Does `PickLowAmmoWeaponForDrop` pick an owned proxy, and does an ammo crate then give ammo to the proxy id?
4. What does the game cache when a weapon is equipped (cooldown timer, model handle, sound bank) and where? This decides what the swap must reset.
5. Can the native quick select hold the same id in two slots, and what does the commit do if it does? (Overlay option B.)
6. How does the native wheel draw ammo: by id from the ammo array (assumed), or from a cache filled when the wheel opens?
7. Which version rows can a proxy's record chain hold? If a candidate has a single row, levels must be written into that row in place.
8. Can a service provider identify the calling mod from its `openrac_mod*`? If not, "only the owning mod may grant" needs a token returned by `register_weapon` instead.
9. Does the port relay hero shots for RaC2 parties today, and where would a translation hook go?
10. Do the held item banks in `RC2.HDR` (42 banks) limit which presentation weapons can be shown on a level where that weapon is not normally available?

## Source files and functions

The sources are rac2-decomp at the pinned commit `c1fb0816`, OpenRAC `develop`, EQS 2.0.2 (`64e822b`) and noire342/openrac-mods, all read in December 2026.

| Area | File | Functions or symbols |
|---|---|---|
| Give, order list | `rac2-decomp/src/game/00288308.c`, `002883E8.c` | `GiveInventoryItem`, inventory order list |
| Quick select | `src/game/002880E0.c`, `src/game/0033F030-radial-g8.c` | `g_weapon_menu_slots[8]`, the radial menu |
| Versions, upgrade | `src/game/00287E98.c`, `002887B0.c` | version chain, level-up, `Item_Upgrade` |
| Equip | `src/levels/shared/L00_002AFBC0-equip.c` | `ApplyHeroEquipmentRequest`; `func_002AD860` (`Item_Equip`) |
| Ammo | `src/levels/shared/L00_002B2120.c`, `L00_002D3FB8.c` | `weapon_add_ammo` |
| Start grants | `src/game/00290978-rc2.c` | `level_grant_starting_items` (ids 0x1E, 0x2A, 0x2F) |
| Record reads | `src/game/003439A0.c` | `slot_to_record` |
| Names, addresses | `include/names/executable.h`, `shared_levels.h`, `symbol_addrs/{usa,usa-v2,eu}` | `g_item_seller_flags`, `g_starting_items_granted`, `g_throw_weapon_index` |
| Level programs | `docs/build/levels.md`, `docs/game/moby-dispatch-tables.md` | level overlay base, `lvl.vtbl` |
| SDK RaC2 hooks | `OpenRAC/sdk/include/openrac/games/rac2.h`, `rac2.hpp` | `Item_Give`, `Item_Equip`, `Weapon_TakeAmmo`, `Weapon_LevelUp`, `Item_Upgrade`, `Vendor_*`, `Text_ById`, `Save_Serialize` |
| SDK core | `sdk/include/openrac/openrac_mod.h`, `mod.hpp` | `service_provide`, `service_find`, `on_mods_loaded`, `moby_spawn_live`, `on_moby_hit`, `moby_hit`, `openrac_shot`, `party_rules_publish` |
| SDK docs | `sdk/docs/native-cpp.md`, `mods-together.md`, `manifest.md`, `rac1-weapons.md` | C++ entry, services, `multiplayer` field, RaC1 precedent |
| RaC2 shots | `port/game/rac2/host/weapon_shots.c` | shot spawns wrapped per weapon (classes 1498, 3799, 3329, 1496, 121, 3300, 3684, 203, 4966) |
| RaC1 precedent | `port/game/common/mod_weapon_native.inc`, `mod_weapon_wheel.inc` | `rac1_weapon_register`, paged wheel |
| Party | `port/game/common/mod_api/party.cpp` | `api_party_rules_publish` (1024 bytes) |
| EQS | `src/rac2.cpp`, `src/mod.cpp`, `include/expanded_quick_select/{compat_api.h, rac2_inventory.hpp, slot_store.hpp, wheel_bridge.h}` | `project`, `restore`, `valid_game_slots`, `sync_inventory`, `kWheelClosedSelection`, `SlotStore`, Weapon Wheel Pause discovery |
| Revolverator | `README.md`, `docs/COMPATIBILITY.md`, `docs/API.md` | single carrier (Walloper, id 18), logical key `0x10012` |
