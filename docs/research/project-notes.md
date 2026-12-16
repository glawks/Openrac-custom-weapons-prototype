# Project notes: RaC2 weapon system quick reference

The running notes kept alongside the research (a copy of the project's working memory, tidied),
as of 2026-12-16. Detailed evidence is in the other files; where they disagree, the numbered docs
in `docs/` are newer.

## Documents

- Investigation: [registry-investigation.md](registry-investigation.md) (Claude Doc
  https://claude.ai/artifact/DT9LacFa59NjDvuSuYV9w6)
- Framework design: [framework-design.md](framework-design.md) (Claude Doc
  https://claude.ai/artifact/6kEWn6okuadwBVnJmnSR1z). Recommends a base mod `openrac-weapons`
  with registry and catalog services, string ids `<mod-id>/<name>`, two hand proxies plus display
  proxies. Stage 1 verifies spare ids on the discs, stage 2 proves proxy swapping.
- Prototype findings: [../00-environment.md](../00-environment.md),
  [../01-borrowed-id-safety.md](../01-borrowed-id-safety.md),
  [../02-proposal-next-stages.md](../02-proposal-next-stages.md),
  [../03-phase2-registry.md](../03-phase2-registry.md).

## Sources

OpenRAC/OpenRAC (port and SDK), OpenRAC/rac2-decomp at the pinned commit `c1fb0816`,
OpenRAC/openrac-mods. All three releases' C is 100% matched in the decomp.

## Key facts (NTSC-U v1.01 addresses)

Per-release addresses are in [`src/backend/rac2/discs.hpp`](../../src/backend/rac2/discs.hpp).
Roughly: PAL's resident arrays at 0x1395xx are +0x80 and those at 0x1A7xxx are +0x88; v2.00's
0x1A7Axx/0x1A7Bxx arrays are +8 and its record table -0x80.

- 56 item ids (0..55). Per-item arrays in resident memory (below 0x1A7C80): record row u8
  0x139568, ammo s32 0x139688, experience s32 0x139868, mod bits u8 0x1A7A80, chunk-45 bytes
  0x1A7AB8, owned u8 0x1A7AF8, new u8 0x1A7B30.
- Item record table: 0xE0-byte rows, version links at +0x4A (next) and +0x4C (previous), in each
  level's program (boot 0x239BA0, the L00 group 0x262570), rewritten at each level load. Rows
  0..55 are the base rows (row == id); upgrade rows run to 118.
- Weapons list (inventory order) 32 bytes, low 6 bits the id, so ids must stay below 64. Quick
  select: 8 s32 slots at 0x1A73B8. Equipment slots: s32[7] at 0x1A7398. Vendor list: 64 rows.
- Hero record 0x189E20: item in hand at +0x1248, held moby at +0x1220.
- Weapon behaviour is the held moby class's update in each level's table; held models come from
  42 item banks in RC2.HDR.
- **Stock weapon code reads its own record row by a constant id** (the Lancer reads row[0x1E]).
  Only ammo, the hand, the HUD and the quick select follow a proxy id, so stat reskins through a
  proxy's record do not work.
- RaC1 already has native-backed custom weapons in the port (`sdk/docs/rac1-weapons.md`,
  `port/game/common/mod_weapon_native.inc`, `mod_weapon_wheel.inc`): a reserved spare id, copied
  records, a host fire callback and paged menus.
- Mod save sidecar: `save_data_set`, up to 64 KB, written as `<save>.moddata`.
- RaC2 live shot classes the port wraps (`weapon_shots.c`): 1498, 3799, 3329, 1496, 121, 3300,
  3684, 203, 4966. `on_moby_hit` can be taken by only one mod.

## Borrowed ids (phase 1)

- Ruled out: 0 (empty value, experience sink), 6 (owned from the start), 15 (glove-throw input,
  crate ammo), 34 (throw weapon), 47 (helmet), 48 (Barlow NPC gives it), 52 (plain boots).
- Clean in code on all three releases: 1, 11, 33, 35, 40. Still need the runtime probe
  (`probes/id-probe`) before use: record rows, the weapons-list mapping table (0x2403C0), level data.

## EQS (Expanded Quick Select 2.0.2)

Shows pages by writing native ids into the 8 quick select slots (0x1A73B8 on v1.01) and the HUD
cache (0x255170); the game does the equip; the committed slot is read from 0x1B1900 (v1.01).
Filters owned ids with an icon other than 0 or 0xEA7E. It already finds the Weapon Wheel Pause
service in `on_mods_loaded`, which is the precedent for an optional catalog lookup. Its
`sync_inventory` would treat a bound proxy as a vanilla item.

## Working conventions

- Findings go into `docs/` in this repository as Markdown, so they can be read outside Claude.
- Each stage is proposed and approved before it is built.
- Commits are authored by glawks, with Claude as co-author.
