# Changes from RACRL's Blaster Dev 0.5.5

This folder is RACRL's "Expanded Arsenal - Blaster Dev" 0.5.5 (GPL-3.0-or-later),
ported by glawks in December 2026 to run as a custom weapon of `openrac-weapons`
(the framework in this repository). It is still GPL-3.0-or-later. RACRL's
LICENSE, `notices/` and SPDX headers are kept. Below is every change.

## Kept unchanged

`src/assets.h`, `barrel.h`, `blaster.h`, `blaster_play.h`, `blaster_target.h`,
`blaster_tone.h`, `feedback.h`, `gc_damage.h`, `gc_world.h`, `grip.h`,
`presentation.h`, `sprites.h`, `voices.h`, `world.h`, `local/falloff.glb`,
`local/falloff.png`, `billboard.py`, `LICENSE`, `notices/`.

## Removed

- `src/registry.h`, `src/catalog.h`: bound item 15 and filled its row from the
  Gravity Bomb row. The framework now owns the item (borrowed id 33, look 42).
- `src/icons.h`: installed the HUD icon into item 15's row.
- `src/grid.h`, `src/pages.h`: quick select pages and wheels.
- `src/vendor.h`: the Barlow vendor row.
- `src/session.h`: swapped item 15's fields around saves.
- `src/crt.def`, `src/kernel32.def`, `build.py`, `sdk/`, `lib/`: RACRL's own
  build. The mod is built by this repository's CMake against the pinned SDK.

## Added

- `src/framework.h`: finds `openrac-weapons/registry` v1 in `on_mods_loaded`
  and registers `racrl-blaster/blaster` (look 42, 200 max ammo, 100 at start,
  `ORW_FIRE_CUSTOM`, three levels). Provides the names the weapon files use
  (`binding_for`, `primary`, `ITEM` = 33, `registry`), the trigger callback
  that gives the fire button state, and the framework's ammo, XP and level.
- `CMakeLists.txt`, `CHANGES.md`.
- `src/local_files.h` and `tools/embed_local.py` (0.1.2): `local/falloff.glb`
  and `.png` as bytes, written into the mod folder at load, because the SDK
  packager leaves `local/` out of the archive (0.1.0 and 0.1.1 drew no bolts).
- `LICENSE-THIRD-PARTY.txt` (0.1.2): `notices/` joined, so the archive has it.

## Changed

- `src/blaster_mod.c`
  - Includes `framework.h` instead of the removed headers.
  - `_fltused` only when not built with MSVC (its runtime defines it).
  - No `on_pad` callback: `held` comes from the framework's trigger callback,
    because openrac-weapons masks Circle for a custom-fire weapon first.
  - The per-load item binding and Oozla auto-grant are gone. The frame waits
    for registration and the prop, then reads ammo, owned and in-hand from
    the framework. "Selected" is the framework saying the weapon is in hand.
  - Each shot asks the framework's `shoot()` for its round instead of writing
    `AMMO(15)`. A refused shot is not launched.
  - The selection log line shows the framework's XP and level.
  - Load: no item-binding check; no `Item_Give`, `Text_ById`, HUD texture or
    menu text functions; no `Save_Serialize`, `Item_Colors`,
    `Vendor_BuildList` or `Weapon_TakeAmmo` hooks. `Moby_GetHitMessage` and
    `Moby_RecordDeath` stay (kill credit). Mod id `racrl-blaster`, 0.1.0.
- `src/assets.h` (0.1.1): finds its own folder from the port's `plugins_folder`
  (plus `racrl-blaster`) before falling back to the DLL's path, makes
  `local/` if missing, and logs why a cache file could not be written.
- `src/equipment.h`: the `Weapon_TakeAmmo` guard and `isolate_button` are
  gone (the framework blocks the native spend and masks the button).
  `isolate_hand`/`release_hand` stay.
- `openrac-mod.json`: id, name, version, author and description; requires
  `openrac-weapons >= 0.8.0`; hooks reduced to `rac2.moby.record_death` and
  `rac2.combat.get_hit`; no plugin entry (the build writes it).
- `README.md`: a note at the top about the port.

## Behaviour that follows

- Kill credit: `gc_damage.h` still writes the item into the dying moby's
  credit byte before the game's `Moby_RecordDeath`; that item is now 33, and
  openrac-weapons moves the XP the game gives id 33 to the Blaster's own XP.
- Still NTSC-U only. Since 0.1.3 it works on every planet (`blaster_mod.c` and
  `presentation.h` no longer check for levels 1 and 4). Where the hidden hit
  sender (class 0x4a8) cannot spawn, hits are skipped, as in RACRL's code.

## 0.2.0 (18 Dec 2026)

- RACRL's `icons.h` is back, unchanged. After each level load the mod installs RACRL's own Blaster icon (key 61515, from `hud_icon`) into the game's icon tables, and hands it to openrac-weapons with `set_icon` (0.13.0 or later; older versions keep the Gravity Bomb icon). The quick select slot and the HUD then show the Blaster's own picture.
