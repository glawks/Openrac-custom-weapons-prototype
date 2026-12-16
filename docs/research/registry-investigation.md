# OpenRAC custom weapon registry investigation

> Exported from the Claude Doc https://claude.ai/artifact/DT9LacFa59NjDvuSuYV9w6 on 2026-12-16. Its diagrams are reproduced as text. Later findings live in the other files in this folder.


2026-12-16

## Summary

A custom weapon registry for Ratchet & Clank 2 is feasible only as a **hybrid**: OpenRAC owns custom weapons on the host and leases a small pool of spare native item ids to them while the engine needs to see them. A registry the engine never sees cannot work, because every weapon system indexes fixed 56-entry arrays by a native id below 64.

- **Why not fully independent:** ids are capped at 56 by packed save arrays and at 64 by a 6-bit field; weapon behaviour is moby class code copied into all 27 level programs.
- **Why the hybrid works:** the port can wrap any game function by name and swap guest memory around a call, and RaC1 already ships native-backed custom weapons this way.
- **First step:** prove which of 12 unnamed ids are safe to lease on all three discs, then port RaC1's model to RaC2.

The three releases share ids, record layout and logic; only addresses move, by a different delta per block.

## Sources examined

All findings are read from public source, with nothing built or run. References are to these trees as cloned on 2026-12-16.

| Source | What it holds | Revision |
|---|---|---|
| [OpenRAC/OpenRAC](https://github.com/OpenRAC/OpenRAC) | Port (`port/game/rac2*`), SDK (`sdk/`), decomp patches | `develop` HEAD |
| [OpenRAC/rac2-decomp](https://github.com/OpenRAC/rac2-decomp) | Matching decomp of all three RaC2 releases (`src/`, `src/pal/`, `src/us2/`, `include/`, `symbol_addrs/`) | `c1fb0816` (OpenRAC's pinned commit, 2026-11-27) |
| [OpenRAC/openrac-mods](https://github.com/OpenRAC/openrac-mods) | Existing mods that touch weapons and ammo (`ammo-max`, `item-randomizer`, `multiplayer`, `cheats`) | `master` HEAD |

A warning on the decomp's own headers: some enums in `include/gadgets.h` and `include/structs.h` are marked as recovered from prototype builds, and parts conflict with retail code. This doc treats a header as evidence only where retail functions confirm it.

## How the vanilla weapon system works

Going Commando has no separate weapon list. Weapons, gadgets, packs, boots and key items share one **item id space of 56 ids (0 to 55)**, and every per-item array is a fixed 56-entry block in resident memory. Addresses below are NTSC-U v1.01 unless marked.

### Item ids

Ids are fixed by the game, not assigned at runtime. Examples confirmed by `item-randomizer/src/rac2/logic2.c` and the SDK hook docs: 2 Heli-Pack, 10 wrench, 12 Bomb Glove, 22 Chopper, 26 Blitz Gun, 30 Lancer, 42 Gravity Bomb, 44 RYNO II, 53 Walloper, 55 Hypnomatic. Ids 0, 1, 6, 11, 15, 33, 34, 35, 40, 47, 48 and 52 have no name in the randomizer's table; whether any is truly unused is not yet verified.

### Per-item state (resident, survives level loads, saved)

| Data | Address (v1.01) | Type | Evidence |
|---|---|---|---|
| Active version row per item | `0x139568` (`g_item_slot_to_record`) | `u8[56]` | `src/game/00287E98.c`, `00288308.c` |
| Current ammo per item | `0x139688` (`g_item_ammo_counts`) | `s32[56]` | `src/levels/shared/L00_002D3FB8.c` (`weapon_add_ammo`) |
| Experience per item | `0x139868` | `s32[56]` | `Weapon_LevelUp` in `sdk/include/openrac/games/rac2.h` |
| Owned flag | `0x1A7AF8` (`g_item_owned_flags`) | `u8[56]` | `00288308.c`, randomizer `R2_ITEM_COUNT` |
| Newly acquired flag | `0x1A7B30` | `u8[56]` | `00288308.c` |
| Inventory order list | `g_vendor_item_list` (sda) | 32 bytes: low 6 bits id, `0x40` owned, `0xFF` free | `src/game/002883E8.c` |
| Quick select slots | `g_weapon_menu_slots` (sda) | `int[8]` | `src/game/002880E0.c` |

The arrays are packed back to back with other save data; for example `0x1395AC` and the story bytes at `0x1395B8` follow the version-row array directly.

### The item record table (per level, rebuilt on every load)

Each item points, through its `u8` version row, into a table of **0xE0-byte records**, one row per weapon version. Rows are linked: `+0x4A` next version, `+0x4C` previous. The table lives in each level program's data (boot copy `0x239BA0`; the L00 level group's at `0x262570`), so a level load overwrites it. The SDK's `weapon_record` already resolves the live copy.

| Offset | Field | Source |
|---|---|---|
| `+0x00` | exists | `symbol_addrs/usa-v2` notes, `00288308.c` |
| `+0x04` | upgrade level byte | `symbol_addrs/usa-v2` |
| `+0x0C` | equip mode | `symbol_addrs/usa-v2`, `002880E0.c` |
| `+0x14` | held moby class | `symbol_addrs/usa-v2` |
| `+0x3C` | HUD icon id | `symbol_addrs/usa-v2` |
| `+0x48` | name text id | `symbol_addrs/usa-v2` |
| `+0x50`, `+0x54`, `+0x70` | shot speed, rate, damage | `weapon_record` doc in `openrac_mod.h` |
| `+0x6C` | XP to next version (x32) | `00287E98.c` |
| `+0x80` | price | `Vendor_Price` doc |
| `+0x88`, `+0x8E`, `+0x92` | sells ammo, capacity, starting ammo | `00288308.c`, `L00_002D3FB8.c` |

### Lifecycle of a weapon

1. **Grant.** `GiveInventoryItem` (`func_00288308`, SDK `Item_Give`) returns if the owned byte is set, else sets owned and new bytes, seeds ammo from `+0x92`, inserts the id in the inventory order list and queues it into a free quick select slot. Id 16 has a special case.
2. **Equip.** `Item_Equip` (`func_002AD860`) posts a request; the hero's update applies it in `ApplyHeroEquipmentRequest` (`src/levels/shared/L00_002AFBC0-equip.c`). The hero has four item slots of 0x50 bytes at hero `+0x1220`; slot 0 is the hand. The quick select writes the chosen id into `g_menu_choice_table`.
3. **Spawn the held model.** `SpawnHeroItemMobies` and `update_hero_item_mobys` (`L00_002B2120.c`) create a moby of the record's class. Held models come from 42 fixed item banks on the disc (`RC2.HDR +0x4B3C`, loaded by `func_00294988`; `docs/port/RAC2_NOTES.md`).
4. **Fire and update.** There is no central fire function. Each weapon's behaviour is its moby class's `UpdateMoby_<class>` in the level's `lvl.vtbl` (`docs/game/moby-dispatch-tables.md`), for example `UpdateSpreadWeapon`, `UpdateChargedWeapon`, `UpdateLockOnWeapon`. Those updates spawn shot mobys (`port/game/rac2/host/weapon_shots.c` lists nine spawns) and post damage with `Moby_PostHit` (`func_002A8E20`), whose request carries a weapon mask.
5. **Ammo.** `weapon_spend_ammo` (`func_L00_002D3F30`, SDK `Weapon_TakeAmmo`) and `weapon_add_ammo` (`func_L00_002D3FB8`) index the ammo array by id and clamp to the record's `+0x8E`. Pickups choose a low-ammo owned weapon (`PickLowAmmoWeaponForDrop`).
6. **Progression.** Kills add XP; at the row's `+0x6C` step `Weapon_LevelUp` (`func_00287EB0`) moves the version row along `+0x4A`. The vendor's Mega purchase (`Item_Upgrade`, `func_002887B0`) moves two rows, or one for ids 12, 14, 17, 18 and 53.
7. **Vendor.** `Vendor_BuildList` (`func_002F6608`) fills up to 64 rows of 0x18 bytes at `g_vendorUi +0x140` from the inventory order list; `Vendor_Price` reads the record's `+0x80`.
8. **Destruction.** Shots end when their moby dies; the held moby is released by `hero_release_item_slot` on switch, and every moby and the record table vanish at level unload. Ownership, ammo and XP persist in the resident arrays and the save.

### Hardcoded assumptions found

- Weapon behaviour is keyed to fixed ids in code: `g_bouncing_weapon_index` at `0x139574` and its siblings in `include/names/executable.h` are just entries of the version-row array for one item each.
- `ApplyHeroEquipmentRequest` special-cases ids 9, 10, 0x1F and 0x2D; `Item_Upgrade` switches on ids 12 to 53; `GiveInventoryItem` special-cases id 16.
- The inventory order list stores ids in 6 bits, so no id can exceed 63, and the SDK's `weapon_look` refuses ids outside 0 to 63.

## Differences between PAL, NTSC-U v1.01 and NTSC-U v2.00

The three releases share one decomp and the same item ids, record layout and logic; what moves is addresses, by a different delta per block. Nothing found so far changes the weapon design itself, but every address must go through the port's per-release mapping (`RAC2_ADDR`, `RAC2_LADDR`, `RAC2_K` in `port/game/rac2/README.md`), never be hardcoded.

| Data | NTSC-U v1.01 | NTSC-U v2.00 | PAL | Source |
|---|---|---|---|---|
| Version-row array | `0x139568` | `0x139568` | `0x1395E8` | `symbol_addrs/eu`, `usa-v2` |
| Ammo array | `0x139688` | `0x139688` | `0x139708` | same |
| XP array | `0x139868` | `0x139868` | `0x1398E8` | same |
| Owned flags | `0x1A7AF8` | `0x1A7B00` | `0x1A7B80` | decomp C; `usa-v2` and `eu` notes |
| Boot item record table | `0x239BA0` | `0x239B20` | `0x239BA0` | `symbol_addrs/usa`, `usa-v2`, `eu` |
| `GiveInventoryItem` | `0x288308` | `0x288D30` | `0x288C20` | same |
| Vendor list (`g_vendorItemList`) | `0x21F380` | `0x21F300` | `0x21F380` | `eu` notes |

Other release facts that matter here:

- **Tick rate.** PAL runs 50 ticks a second, NTSC-U 60. Cooldowns, HUD timers and fire rates must be stated in seconds or converted, as RaC1's custom weapons already do (125 vs 150 HUD ticks).
- **Text ids differ** between PAL and NTSC-U (cheat menu labels `0x2C5C` vs `0xBD7`), so a custom weapon's name cannot reuse a vanilla text id across releases; the port's text slots (`OPENRAC_RAC2_TEXT_SLOT 0x7F10`) avoid that.
- **SDK coverage differs.** Most RaC2 hook points exist on all three discs, but the givers' moby updates (`Moby_DynamoPickup_Update` and others) are NTSC-U v1.01 only for now (`rac2.h`).
- **v2.00 and PAL notes conflict in places.** The EU notes quote "USA" addresses that match v2.00, not v1.01. Treat per-release addresses as needing a check against the port's release tables before use.

## Feasibility and hard limits

An independent registry is feasible as the **source of truth**, but not as something the engine reads directly. Every engine system that touches a weapon indexes a fixed 56-entry array by a native id, so a custom weapon must be presented to the engine as a native id at the moment the engine looks. The registry can own identity, ownership, ammo, XP and behaviour on the host side; the engine can only ever see a borrowed native id.

### What blocks a purely independent registry

| Limit | Where | Why it matters |
|---|---|---|
| 56 ids, packed arrays | `0x139568`, `0x139688`, `0x139868`, `0x1A7AF8`, `0x1A7B30` | Arrays sit back to back with other save data; they cannot grow in place |
| 6-bit id field | inventory order list (`002883E8.c`), `weapon_look` | No native id above 63 can be listed, even if arrays grew |
| `u8` version row | `0x139568` | At most 256 record rows across all items and versions |
| Record table per level | level program data, rewritten on load | Custom records must be re-installed after every level load |
| Behaviour by moby class | `lvl.vtbl` per level | Firing is a class's update in level code; a new class needs a host-side update |
| Held models in 42 disc banks | `RC2.HDR +0x4B3C` | A new model needs the port's own mesh path, not a disc bank |
| Id special cases in code | equip, upgrade, give | A borrowed id inherits any special case its native owner has |
| Fixed UI capacity | 8 quick select slots, 32 inventory entries, 64 vendor rows | Extra weapons need paging or host-drawn UI |
| Save format | IFF blocks 9 and 10, 56 entries | Custom state must live in the mod sidecar, not the save |

### What makes it workable

- **The port runs the game as native C over guest memory.** OpenRAC can wrap any function by name (`api->hook`), on all three discs, and swap guest bytes around a call. RaC1's paged weapon wheel already does exactly this (`port/game/common/mod_weapon_wheel.inc`).
- **RaC1 has a working precedent.** `rac1_weapon_register` (SDK 1.33, `sdk/docs/rac1-weapons.md`, `port/game/common/mod_weapon_native.inc`) takes a spare native id, copies a stock weapon's records into it, fires through a mod callback and pages the menus.
- **RaC2 already exposes the pieces.** Hooks for `Item_Give`, `Item_Equip`, `Weapon_TakeAmmo`, `Weapon_LevelUp`, `Item_Upgrade`, `Vendor_BuildList`, `Vendor_Price`, `Item_Colors`, `Text_ById`, `Save_Serialize`; plus `weapon_record`, `on_weapon_fire`, `moby_spawn_live`, `weapon_look`, `on_moby_hit` and `moby_hit` (SDK 1.29+).
- **Mod save data exists.** `save_data_set` keeps up to 64 KB a mod beside each save (`<save>.moddata`), which is where custom ownership, ammo and XP belong.

### Verdict

A second registry that the engine knows nothing about cannot make a weapon usable on its own. A registry that owns the data and **leases a native id while a custom weapon is in play** can, with no change to the vanilla arrays, the record table layout or the save format. The number of custom weapons is then limited by host memory and UI paging, not by the 56 ids; the number usable at the same instant is limited by how many proxy ids can be safely borrowed.

## Proposed architecture

The registry is the single owner of every custom weapon; the engine sees one only through a leased native id, and vanilla ids, arrays and saves are never changed.

*Diagram (as text): mods talk only to the registry; the engine only ever sees native ids.*

```text
 Mods                       OpenRAC host                       Game, guest memory
                            Save sidecar                       Vanilla item arrays
                            (save.moddata, 64 KB,              (56 ids, unchanged,
                             vanilla save untouched)            read by native id)
                                  ^ v
 Weapon definition --register--> Weapon registry  <--hooks--  Engine systems
 (string id, name, icon,         (keyed by string id;          (quick select, HUD,
  stats and versions)             owned, ammo, XP, version)     vendor, equip, firing)
                                  v
 Callbacks  <-----calls-------- Lease and dispatch --lease--> Leased proxy ids
 (fire, update,                 (lends a spare native id,     (mirror registry data,
  equip, holster)                calls the mod on fire)         only while in use)
```

A mod registers a definition and callbacks. The port's hooks on give, equip, ammo, quick select, vendor and fire consult the registry; when the engine must see a custom weapon, the lease manager copies its state into a spare native id and copies it back on release. Saves stay vanilla, with custom state in the mod sidecar.

## Engine systems that need integration

"Reuse" means the engine's code runs unchanged on a leased proxy id. "Hook" means wrapping an existing hook point or adding one. "New" means host-side code the engine never had.

| System | Approach | Engine entry points | Notes |
|---|---|---|---|
| Grant and ownership | Hook | `Item_Give` (`func_00288308`), the givers' moby updates | Registry grant writes the sidecar; the proxy's owned byte is set only while leased |
| Quick select ring | Hook + new | `g_weapon_menu_slots[8]`, quick select draw `func_0033FB98`, `Item_Colors` | Port RaC1's paged ring; swap the eight slot ids around the draw and choice |
| Pause weapons grid | Hook + new | grid `func_00337210`, inventory order list | Same paging; icons via record `+0x3C` or a host-drawn icon |
| Equip and switch | Reuse + hook | `Item_Equip`, `ApplyHeroEquipmentRequest` | Lease a proxy id on equip, release on switch away |
| Held model | New | `SpawnHeroItemMobies`, record `+0x14` | Proxy borrows a stock class for pose; draw the mod's mesh over it (`moby_model_*`, props) |
| Firing and update | New (callback) or reuse | the proxy class's `UpdateMoby_<class>`, `Weapon_TakeAmmo` | Callback weapons suppress the stock fire; reskin weapons let it run with patched stats |
| Projectiles and damage | Reuse | `moby_spawn_live`, `Moby_PostHit`, `on_moby_hit` | Shots must carry a mask the hit code accepts; custom damage scaled in `Moby_PostHit` |
| HUD ammo | Reuse | `DrawWeaponSelectWheel`, ammo `0x139688[id]`, record `+0x8E` | Correct while the proxy's ammo mirrors the registry |
| Ammo pickups | Hook | `PickLowAmmoWeaponForDrop`, `weapon_add_ammo` | Pickups only see leased ids; route to the registry |
| XP and levelling | Hook | `Weapon_LevelUp`, XP `0x139868`, `Moby_RecordDeath` | Track XP in the registry; version rows only matter for the proxy's stats |
| Upgrades and mods | Hook | `Item_Upgrade`, mod flags table | Mod flags per id need a registry field |
| Vendor | Hook | `Vendor_BuildList`, `Vendor_Price`, `Vendor_DrawList`, `Vendor_Preview`, purchase dialog | Append rows after the original's; buy writes the registry |
| Names and text | Hook | `Text_ById`, slots `0x7F10` to `0x7F17` | Only 8 port text slots; may need more |
| Save and load | New | `save_data_set`, `Save_Serialize`, `on_save_data` | Restore proxy ids before `Save_Serialize` so the disc save stays vanilla |
| Level load | Hook | `Level_Load` | Re-install leased proxy records each load |
| Collection progress | Hook | `Hero_UpdateCollectionProgress` | Keep custom weapons out of vanilla completion counts |
| Multiplayer | New | `figure_shot`, party rules | Clients must agree on registry ids; RaC2 co-op does not share the world yet |

## Mod developer API sketch

The recommended shape is a **definition struct plus callbacks**, like `openrac_rac1_weapon`, with a string identifier instead of a native id. Mods never see the proxy id; the port maps it. A sketch, not a proposal for exact names:

```c
typedef struct openrac_rac2_weapon {
    uint32_t size;                 /* sizeof, for versioning */
    const char* id;                /* "mymod.plasma_lance": unique, stable across saves and clients */
    const char* display_name;      /* up to 40 printable ASCII */
    const char* description;
    int32_t presentation;          /* stock weapon id for hand pose, fire animation, base stats */
    uint32_t behaviour;            /* RESKIN (stock update runs) or CALLBACK (mod fires) */
    const char* icon_png;          /* host-drawn icon; 0 keeps the presentation's */
    const char* weapon_mesh;       /* optional .glb held model */
    int32_t capacity, initial_ammo, ammo_per_shot;
    float cooldown_seconds;        /* converted to 50 or 60 ticks by release */
    int32_t weapon_price, ammo_price;
    const openrac_rac2_weapon_version* versions;  /* damage, rate, XP step per version */
    int32_t version_count;
    uint32_t flags;                /* EXTERNAL_SHOP, EXTERNAL_AMMO, NO_HELD_MODEL, NO_VENDOR */
    int  (*fire)(void* user, const openrac_rac2_weapon_ctx* ctx);   /* non-zero: a shot was made */
    void (*update)(void* user, const openrac_rac2_weapon_ctx* ctx); /* every tick while held */
    void (*on_equip)(void* user), (*on_holster)(void* user);
    void (*on_version_up)(void* user, int32_t version);
    void* user;
} openrac_rac2_weapon;

int32_t rac2_weapon_register(openrac_mod*, const openrac_rac2_weapon*);  /* load only; returns a handle */
int     rac2_weapon_grant(openrac_mod*, int32_t handle);
int     rac2_weapon_ammo(openrac_mod*, int32_t handle, int32_t delta);
int     rac2_weapon_state(int32_t handle, openrac_rac2_weapon_status* out);   /* owned, ammo, xp, version */
```

Design choices behind it:

- **String ids.** Two mods cannot collide on a number, saves survive mod load order, and multiplayer can match weapons by name. The port assigns the runtime handle.
- **A presentation weapon.** The engine needs a stock id for the hand pose, the fire animation and the fallback model and icon. This is the only vanilla dependency a mod states.
- **Two behaviour modes.** RESKIN lets the stock update fire with the custom record's stats, which costs a mod nothing. CALLBACK suppresses the stock fire and calls the mod, which can use `moby_spawn_live`, `moby_hit` and particles. Interfaces or engine structures would leak guest layout into mods.
- **Port-owned persistence.** The port saves ownership, ammo, XP and version per string id in its own sidecar, so mods do not each reimplement it.

## Alternative architectures compared

The hybrid (D) is the recommendation: it is the only option that removes the 56-id ceiling without changing vanilla memory layout or saves.

| Approach | How it works | Compatibility | Maintainability | Complexity | Weapon ceiling |
|---|---|---|---|---|---|
| A. Fully independent registry | Engine reads custom data directly | Breaks: every reader indexes 56-entry arrays | Would need hundreds of functions rewritten across 27 level programs and 3 releases | Very high | Unlimited, in theory |
| B. Extend the arrays | Relocate the per-item arrays to larger host buffers, patch every reader | Breaks saves and the 6-bit id field; conflicts with mods that read fixed addresses | Poor: each release, each level copy | High | 64 ids at most without more patching |
| C. Virtual registry on spare ids (RaC1's model) | Each custom weapon permanently owns one unused native id | Good, vanilla untouched | Good, already proven in RaC1 | Low to medium | Number of truly unused ids (unverified, at most about 12) |
| D. Hybrid: registry + leased proxy ids | Registry owns data; a small pool of proxy ids is leased to whichever custom weapons are on screen or in hand | Good, vanilla untouched, saves stay vanilla | Medium: lease and release must be exact | Medium | Unlimited owned; pool size at once |
| E. Proxy by replacing a vanilla weapon | Custom weapon temporarily borrows a weapon the player owns | Poor: player loses the vanilla weapon's state while borrowed | Fragile | Medium | Unlimited, but intrusive |
| F. Metadata on vanilla records | Extra host data keyed by native id | Good | Good | Low | Not new weapons: only changes existing ones |

A and B fail on the same facts: the arrays are packed with other save data, ids are 6-bit in the inventory list, and the weapon code is copied into every level program. C is the fastest route and reuses RaC1 code, but its ceiling is small and depends on proving ids unused. D generalises C: with one proxy id it already supports any number of owned custom weapons, one in hand at a time, and with a pool of four to eight it can fill a quick select page.

## Recommended implementation strategy

Build the hybrid in stages, each shippable on its own and each gated by evidence from the stage before.

1. **Stage 0: prove the proxy ids.** On all three discs, dump the item record table and every reader of the candidate ids 0, 1, 6, 11, 15, 33, 34, 35, 40, 47, 48 and 52: record `+0x00`, any `case` or compare on the id in boot and level code, and any save or story byte tied to it. Output: a verified list of ids safe to lease, per release. Nothing else starts until this exists.
2. **Stage 1: RaC2 port of RaC1's model (approach C).** `rac2_weapon_register` on one proven id, RESKIN only: copy a presentation weapon's record rows into the proxy, set stats, name through `Text_ById`, grant through `Item_Give`. Reuse `mod_weapon_native.inc`'s patch-and-restore pattern. Re-install on `Level_Load`.
3. **Stage 2: host registry and persistence.** Move ownership, ammo, XP and version into a port-owned registry keyed by string id, saved with `save_data_set`. The proxy's guest bytes become a mirror written on lease and read back on release. Restore vanilla bytes around `Save_Serialize`.
4. **Stage 3: leasing.** Allow more custom weapons than proxy ids: lease on equip and quick select draw, release on holster. Handle the edge cases: death and respawn, level load mid-lease, cutscenes that strip inventory (Aranos prison, Boldan), challenge mode.
5. **Stage 4: menus and vendor.** Port the paged quick select and pause grid from `mod_weapon_wheel.inc`; append vendor rows in `Vendor_BuildList` and price them in `Vendor_Price`; icons and meshes through the existing model and prop calls.
6. **Stage 5: CALLBACK weapons.** Suppress the proxy's stock fire while a callback weapon is held, call `fire` and `update`, spend ammo through the registry, damage through `moby_hit` with an accepted mask.
7. **Stage 6: levelling and upgrades.** Registry-defined version rows and XP steps; hook `Weapon_LevelUp` and `Item_Upgrade` for leased ids.
8. **Stage 7: multiplayer.** Match weapons by string id in the party's mod code, send custom shots through `figure_shot` with the string id, once RaC2 co-op shares its world.

Each stage should land with a host test in the style of `port/tests/rac2_weapon_shots_test.c`, run against all three release tables.

## Confirmed facts, assumptions and open reverse engineering

### Confirmed in source

- 56 item ids; owned, new, version-row, ammo and XP arrays are 56 entries each (`00288308.c`, randomizer `R2_ITEM_COUNT`, `symbol_addrs` `byte[0x38]`).
- Item records are 0xE0 bytes, linked by `+0x4A` and `+0x4C`, indexed through the `u8` version row (`00287E98.c`).
- The inventory order list holds ids in 6 bits (`002883E8.c`); quick select has 8 slots (`002880E0.c`, `0033F030-radial-g8.c`); the vendor list has 64 rows (`rac2.h`).
- Level programs overwrite memory from `0x1A7C80`, so the record table and weapon code are per level (`docs/build/levels.md`).
- Give, equip, ammo, level-up and upgrade flows as described, from the decomp C and SDK hook docs.
- RaC1 custom weapons, mod save data and the RaC2 weapon shot API exist in the SDK and port.

### Assumptions

- That at least one of ids 0, 1, 6, 11, 15, 33, 34, 35, 40, 47, 48, 52 is safe to lease on every release. RaC1 found two such ids; RaC2 is unverified.
- That swapping guest bytes around the quick select and pause grid calls works for RaC2 as it does for RaC1.
- That a presentation weapon's held class can stand in for a custom weapon's pose and fire animation without side effects.
- That record field names from `symbol_addrs/usa-v2` (icon `+0x3C`, name `+0x48`) apply to v1.01 and PAL unchanged; the EU notes say the layout is the same, but this was not checked in code.
- Some decomp function names are wrong (for example `help_unlock_entry` is `GiveInventoryItem`); this doc trusts behaviour and the SDK's descriptions over names.

### Needs further reverse engineering

- Every reader of each candidate proxy id, in boot and all 27 level programs, per release.
- The weapon mod flags table (lock-on, shock, acid in `include/weapons.h`): address and indexing.
- How the quick select and weapons grid choose what to draw, and where the selected id flows into equip.
- Whether stock fire can be suppressed cleanly per class (the update of the held moby), and which damage masks enemies accept.
- Which story scripts strip and restore inventory (Aranos prison, Boldan, Siberius thief) and how they treat unknown owned bytes.
- The full set of text slots needed and whether `Text_ById`'s eight slots suffice.
- RaC2 co-op's item sharing, once its world is shared.

## Source files and functions

Paths are relative to each repository root. Function addresses are NTSC-U v1.01.

| Area | File | Functions or data |
|---|---|---|
| Grant | rac2-decomp `src/game/00288308.c` | `func_00288308` GiveInventoryItem |
| Inventory order | rac2-decomp `src/game/002883E8.c` | AddItemToInventoryOrder, 32-entry list |
| Quick select queue | rac2-decomp `src/game/002880E0.c` | quick select slot fill, `g_weapon_menu_slots` |
| Version rows | rac2-decomp `src/game/00287E98.c` | `func_00287EB0` level up, chain walk, seek |
| Mega upgrade | rac2-decomp `src/game/002887B0.c` | `func_002887B0` Item_Upgrade |
| Equip | rac2-decomp `src/levels/shared/L00_002AFBC0-equip.c` | ApplyHeroEquipmentRequest, hero slot layout |
| Held items | rac2-decomp `src/levels/shared/L00_002B2120.c` | hero_update_items_and_flags, SpawnHeroItemMobies |
| Ammo | rac2-decomp `src/levels/shared/L00_002D3FB8.c` | weapon_add_ammo; `func_L00_002D3F30` weapon_spend_ammo |
| Quick select UI | rac2-decomp `src/game/0033F030-radial-g8.c` | InitRadialMenu, `func_0033FB98` |
| Names | rac2-decomp `include/names/executable.h`, `include/names/shared_levels.h` | item arrays, weapon update names |
| Addresses per release | rac2-decomp `symbol_addrs/usa`, `usa-v2`, `eu` | weapon table, vendor, inventory notes |
| Behaviour dispatch | rac2-decomp `docs/game/moby-dispatch-tables.md`, `moby-dispatch.tsv` | `UpdateMoby_<class>` per level |
| Overlays | rac2-decomp `docs/build/levels.md` | level program layout from `0x1A7C80` |
| Hook points | OpenRAC `sdk/include/openrac/games/rac2.h`, `rac2.hpp` | Item_Give, Item_Equip, Weapon_TakeAmmo, Weapon_LevelUp, Item_Upgrade, Vendor_*, Text_ById, Save_Serialize, Level_Load |
| Weapon API | OpenRAC `sdk/include/openrac/openrac_mod.h` | on_weapon_fire, weapon_refire, moby_spawn_live, weapon_look, weapon_record, save_data_set |
| Shots in the port | OpenRAC `port/game/rac2/host/weapon_shots.c` | shot spawns, `rac2_weapon_record` |
| RaC1 precedent | OpenRAC `port/game/common/mod_weapon_native.inc`, `mod_weapon_wheel.inc`, `sdk/docs/rac1-weapons.md` | rac1_weapon_register, paged wheel |
| Port notes | OpenRAC `docs/port/RAC2_NOTES.md`, `port/game/rac2/README.md` | item banks, release mapping |
| Mods using items | openrac-mods `item-randomizer/src/rac2/` | item ids and names, vendor stock |
