# 15. Porting the RACRL Blaster onto the framework (plan)

Status: approved and built 17 Dec 2026 (racrl-blaster 0.1.0). Test steps in [16-racrl-port-testing.md](16-racrl-port-testing.md).

## Why

Our own rewrite (`mods/rac1-blaster` 0.1.0 to 0.3.0) never matched the look
and feel of RACRL's Blaster Dev 0.5.5, which already works in game. The user
asked to use RACRL's code as given and practise making it compatible with the
framework instead. That is also the better test of the framework: a real,
already-working weapon mod should be able to plug in with small changes.

## What RACRL's mod is made of

One C file (`blaster_mod.c`) with about 20 headers that share state. They fall
into two groups.

**Weapon (kept as is):** `blaster.h` (aim, turn, trigger timing),
`blaster_play.h` (shot movement, impacts, launch from the barrel),
`blaster_target.h`, `barrel.h` (30 firing poses), `presentation.h` (RaC1 model
on grip joint 56, opening/idle/firing clips, hiding the held moby),
`gc_world.h`, `gc_damage.h` (hits sent with a carrier moby, receipts, kill
credit at death), `world.h` and `sprites.h` (falloff billboards and sparks),
`feedback.h` (reticle), `grip.h` (muzzle), `voices.h` and `blaster_tone.h`
(the four RaC1 sounds), `assets.h` (reads the model, sounds and HUD icon out of
the prepared RaC1 data).

**Item and menu plumbing (replaced by the framework):** `registry.h` and
`catalog.h` (fills item 15's row from the Gravity Bomb row, gives the item),
`grid.h`, `pages.h`, `icons.h` (its own quick select pages and wheels),
`vendor.h` (Barlow vendor row), `session.h` (swaps item 15 around saves), and
the `Weapon_TakeAmmo`, `Item_Colors`, `Vendor_BuildList` and `Save_Serialize`
hooks.

## The port

New folder `mods/racrl-blaster`, GPL-3.0-or-later, with RACRL's LICENSE,
`notices/` and SPDX headers kept, plus a `CHANGES.md` that lists every edit.
The weapon files are copied unchanged where possible.

| RACRL does | Ported version does |
|---|---|
| Binds item 15 (we ruled 15 unsafe in Phase 1) | Registers `racrl-blaster/blaster` with `openrac-weapons/registry` v1 and uses proxy id 33 (`ITEM` = 33) |
| Fills row 15 from the Gravity Bomb row, rig class 3299 | Registers with look 42 (Gravity Bomb), so the framework copies the same row and the same hand pose |
| Its own model load | Kept: `presentation.h` still makes and attaches the prop. The framework is given no model, so it does not attach or hide anything itself |
| Auto-grant on Oozla with `Item_Give` | Framework menu "Give" / `grant_and_equip`, and `ORW_FLAG_STARTS_OWNED` as a setting |
| Own quick select pages, wheels, vendor row, save swap | Removed. The framework owns the item, menus and save sidecar |
| `AMMO(15)` read and written directly, `Weapon_TakeAmmo` guard | Ammo comes from the framework: `b.ammo` read from `info()`, each shot calls `shoot()`. Native spend is already blocked by the framework for custom-fire weapons |
| Reads Circle in its own `on_pad` and masks it | `held` comes from the framework's trigger callback, because openrac-weapons masks Circle first |
| Kill credit: sets the dying moby's credit byte to its item before `Moby_RecordDeath` | Kept. The byte now says 33, and the framework's own `Moby_RecordDeath` wrapper moves that XP to the Blaster's own XP (Phase 4 path, proven in the 4c-1 probe) |
| Only active on Oozla and Barlow (levels 1 and 4) | Kept for the first test, then widened once it works |
| Windows-only build with its own `build.py` | Built by our CMake and `build.cmd`. Its Windows file calls stay, so the mod is Windows-only for now |

`mods/rac1-blaster` (our rewrite) stays in the repo for reference but is no
longer packaged, so only one Blaster can be enabled.

## Risks

1. **Two `Moby_RecordDeath` hooks.** Both mods wrap it. Whichever runs first,
   RACRL writes the credit byte before the native call and the framework
   snapshots XP around the native call, so either order should work. The test
   log will show `death:` lines to confirm it.
2. **Hiding the held moby.** RACRL suspends the held moby's update and hides
   it with `moby_hide` plus `moby_visuals`. The framework must not also do so:
   registering with no model should keep it out, to check in the first run.
3. **Held class check.** RACRL only attaches when the held moby's class is
   3299. With look 42 that should be what the proxy shows, but if the class
   differs the model won't appear; the log line `attach` will tell us.
4. **Load order.** The manifest will require `openrac-weapons >= 0.8.0`, so
   the service is there in `on_mods_loaded`.
5. **NTSC-U only**, like the original. PAL and v2.00 need its addresses moved.
