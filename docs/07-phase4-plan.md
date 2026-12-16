# Phase 4 plan: two dummy weapons with their own identity and XP

Status: **approved and built** (openrac-weapons 0.4.0), with two changes the user agreed on
16 Dec 2026: a small overlay HUD was added, and the HUD XP mirror was dropped in its favour (see
"HUD"). In-game test steps: [08-phase4-testing.md](08-phase4-testing.md).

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
5. **Ammo you can buy (approved).** A "Buy ammo" row in the Custom weapons menu (not the
   vendor) that spends bolts at the weapon's price, on all three discs.
6. **A HUD of its own (added).** A small overlay panel while a custom weapon is in hand.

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

### HUD

The mod draws its own panel with the SDK overlay (`on_overlay`, 512 x 448 picture units) at the
bottom left, only while a custom weapon is in hand: the weapon's name, its ammo and cap, its
level, and an XP bar to the next level (gold and full at the last level). "LEVEL UP" shows above
it for two seconds after a level-up. The setting `hud` turns it off. The panel is drawn from a
copy the game thread makes each tick, since the overlay may run on the window's thread.

Dropped: mirroring the custom weapon's XP into id 33 so the game's own bar would show it. It was
the riskiest part of the plan (risk 5) and the overlay shows the same thing.

### Level-ups

On a level-up the backend logs it, refills ammo to the new level's cap, and (where the look has
one) can switch the proxy row to a later version row of the look.

Built as: a RaC2 presentation is the look's item id in the low byte plus how many versions on
(`ProxyBackend::look(42, n)`). The backend copies the look's *table row* (first version row ==
item id, then the +0x4A links, stopping at the chain's end), not the player's own current row.
This also means a custom weapon's look no longer follows the player's own upgrades of the real
weapon. test-b ("Test Lobber") switches to the last row of the Gravity Bomb's chain at level 3.
When the look changes while the weapon is in hand, the backend goes through the wrench again.

### Menu (Custom weapons tab)

New info rows: level and XP for each weapon. New actions: "Buy Test Rifle ammo", "Buy Test Lobber
ammo", and "XP to the next level" for each, to test level-ups without a long grind (built as "to
the next level" because the scale of the game's XP units is not known yet).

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
5. **XP mirror on the HUD.** Dropped (see "HUD").
8. **Shot reports.** `on_weapon_fire` tells shots of the Gravity Bomb (class 3300) with a serial,
   so bomb kills are followed. If a port gives no shot calls, a bomb that lands after a switch
   counts for the real Gravity Bomb (logged at load).
9. **XP scale.** The level thresholds (Rifle 3000 / 9000 / 20000, Lobber 2000 / 6000) are in the
   game's raw units and are a guess. Each kill logs its raw XP, so they can be tuned after a test.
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
