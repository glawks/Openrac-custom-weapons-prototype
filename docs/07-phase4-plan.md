# Phase 4 plan: two dummy weapons with their own identity and XP

Status: **proposed, waiting for approval**. Nothing in this document is built yet.

Phase 3 proved the proxy (borrowed id 33) on NTSC-U, PAL and v2.00. Phase 4 turns the two test
weapons into real custom weapons. Each one keeps its own ammo, cooldown, XP and level, and that
state is saved in the mod's sidecar, never in the game's save. The user's decision (Phase 3
testing): **each custom weapon earns its own XP, stored in the mod.**

## Goals

1. **Identity.** Two weapons with their own id, name, description, stats and look:
   - `openrac-weapons/test-a` "Test Rifle": Lancer look (30), 120 ammo, 0.15 s cooldown.
   - `openrac-weapons/test-b` "Test Lobber": Gravity Bomb look (42), 12 ammo, 1.0 s cooldown.
   - Each has its own ammo per shot, ammo price and level table, set in its definition.
2. **Own XP and levels.** Kills made with a custom weapon raise that weapon's XP, and never the
   look's real weapon (30 or 42) or id 33. Levels come from the weapon's own table.
3. **Shots in flight count right.** A thrown bomb that kills after the player switched away
   still credits the custom weapon that threw it (the gap left open in Phase 3).
4. **Saved in the mod.** XP and level go in the sidecar (format 2). Old format 1 sidecars load
   with XP 0.
5. **Ammo you can buy (optional, see decision).** A "Buy ammo" row in the Custom weapons menu
   that spends bolts at the weapon's price, on all three discs.

Out of scope: the real vendor (ammo shop) list, new models, EQS, the HUD weapon name. Those are
Phase 5 to 7 topics.

## Design

### Registry (src/core, engine-free)

- `WeaponDef` gains:
  - `level_xp`: up to 8 XP thresholds (level 1 is 0 XP). Empty means the weapon never levels.
  - `level_max_ammo`: optional max ammo per level (the level-up refills, like the game).
  - `xp_scale`: multiplier on the XP a kill is worth (default 1.0).
  - `ammo_price`: bolts per round for the menu purchase (0 = can't buy).
- `WeaponState` gains `xp` (u32) and `level` (u8).
- New calls:
  - `add_xp(handle, amount)`: raises XP, steps the level, fills ammo on a level-up and returns
    the levels gained.
  - `buy_ammo(handle, bolts_available, &cost)`: tops up the ammo and reports the cost.
- Save format 2: each "ORWS" record appends `u32 xp, u8 level`. Format 1 readers already skip
  fields they don't know, and format 2 reads format 1 with XP 0. The level is recomputed from
  XP on load, so a changed table can't leave a bad level.
- Tests in tests/registry_test.cpp for thresholds, caps, scale, save round trip and format 1.

### Kill credit (backend, rac2)

The game credits a kill in `Moby_RecordDeath` (rac2.moby.record_death). It adds the dead class's
XP to the gun in its damage record. That gun is id 33 for the Lancer look and the real 42 for
the thrown bomb (seen in Phase 3 testing).

The plan hooks `Moby_RecordDeath` and wraps the original:

1. Before: snapshot the XP of id 33 and of each look id in use (30, 42).
2. Call the original.
3. After: for each id whose XP went up, decide who earned it:
   - **id 33**: the custom weapon bound to the proxy right now.
   - **a look id (30 or 42)**: the custom weapon that owns a live shot of that look (below).
     If none of ours is in flight, it was a real kill with the real weapon. It stays.
4. Give the gain (times `xp_scale`) to that custom weapon with `add_xp`, and put the vanilla
   XP back to its snapshot.

This replaces the Phase 3 per-tick XP take-back, which can't tell a real Gravity Bomb kill from
ours. The per-tick check stays only as a safety net for id 33.

### Shot tracking

- `on_weapon_fire` gives each shot's item, slot, class and serial. While the proxy is in hand,
  a shot whose item is 33, or whose item is the look id, is ours. The backend records
  `serial -> custom weapon` and the look id.
- `on_shot_end` removes the serial (gone, impact, expired, level change).
- The Lancer look has no shot moby (`ROUNDS` flag), so its kills come through id 33 in hand,
  which step 3 already covers.
- The table is capped (64 shots) and cleared on level load.

### HUD XP bar

The game's XP bar reads the row of the item in hand (id 33). The backend writes a mirror value
into id 33's XP so the bar shows the custom weapon's progress to its next level, scaled to the
row's step and kept under it. The level-up block on 33 from Phase 3 stays, so the game never
steps the proxy row. The save hook still clears 33's XP.

If the bar misbehaves in testing (for example it flashes a level-up), the mirror is turned off by
a setting and the menu's info rows show XP instead.

### Level-ups

On a level-up the backend logs it, refills ammo to the new level's cap, and (where the look has
one) can switch the proxy row to the look's next version row, such as Lancer to Heavy Lancer.
That look swap is a definition option, off for test-a and on for test-b, so both paths are tested.

### Menu (Custom weapons tab)

New info rows: level and XP for each weapon. New actions: "Buy ammo A" and "Buy ammo B" (if
approved), and "Give 500 XP" to test level-ups without a long grind.

### Version notes

Nothing in this phase adds an address. `Moby_RecordDeath`, `on_weapon_fire`, `on_shot_end` and
`bolts()` are SDK calls that the port maps for all three discs. Row XP and level-up already go
through the Phase 3 engine layer.

## Unresolved risks

1. **The shot's item while 33 is in hand.** Phase 3 showed that the thrown bomb credits 42, so
   the shot probably reports item 42, but it may report 33. The build logs it on the first
   throw. Either way it is mapped to the custom weapon while the proxy is in hand.
2. **Real and custom bombs in flight together.** If the player has the real Gravity Bomb, throws
   one, switches to test-b and throws again, two 42 shots are live. A kill is then credited to
   the shot that ended nearest the kill (`on_shot_end` IMPACT in the same tick), and to the real
   weapon if no match is found. This is rare and gets one test.
3. **Kills that don't go through `Moby_RecordDeath`.** Some bosses and scripted deaths may not.
   Those kills give no XP to anyone, as in the game. Logged, not fixed.
4. **`Moby_RecordDeath` also runs for crates.** Crates give no weapon XP, so the diff sees nothing.
5. **XP mirror on the HUD.** Untested. It falls back to off (see above).
6. **Look swap on level-up.** The next version row may have a different class, which the game
   must load. The Phase 3 row-repair path already handles a class change, but this needs an
   in-game test.
7. **One mod per `on_moby_hit`.** Not used, so it doesn't clash with other mods.

## Test plan (in game, NTSC-U first, then a smoke test on PAL and v2.00)

1. Kill with test-a: its XP rises, the real Lancer's and 33's don't.
2. Kill with a thrown test-b bomb: its XP rises, the real Gravity Bomb's doesn't.
3. Throw a test-b bomb, switch to the wrench before it lands, and kill: test-b still gets it.
4. Kill with the real Gravity Bomb: the real one gets the XP as normal.
5. "Give 500 XP": level-up, ammo refill, look swap on test-b.
6. Save, quit, load: XP and levels come back.
7. Buy ammo (if approved): bolts go down by the price, ammo fills up.
8. Fly to another planet: XP is kept and shots in flight are dropped cleanly.

## Version

The build becomes openrac-weapons 0.4.0. The sidecar format changes from 1 to 2. A 0.3.x mod
can't read a format 2 sidecar's new fields but still loads its ammo.
