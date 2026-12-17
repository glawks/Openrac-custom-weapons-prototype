# Phase 4c-1: hit probe testing (0.6.0)

The plan is in [12-phase4c-plan.md](12-phase4c-plan.md). Before any shot code is written,
this probe checks the thing the Blaster mod's damage depends on. A hit posted with `moby_hit`,
with the hero's held moby (the hidden Lancer) as its attacker, should be recorded by the game
as a hit of the item in hand (33). The kill then credits the bound custom weapon through the
Phase 4 kill credit.

## What 0.6.0 adds

- Two rows in the Custom weapons tab, section "Hit probe (phase 4c)":
  - **Hit the nearest creature (1 damage) as the held weapon**
  - **Kill the nearest creature (1000 damage) as the held weapon**

  Each one posts one hit (mask 0x10001) to the nearest live creature and logs
  `hit probe: ... posted`. Note that "creature" can also be a friendly NPC.
- The setting **Log the game's hits (phase 4c probe)**, off by default and applied at the next
  start. It logs the first 200 hits the game posts that have an attacker, as `game hit: victim,
  attacker (the held weapon), mask, damage, hand`. It takes the game's hit callback, which
  only one mod can have, so it may be refused if another mod already holds it.

## Steps (NTSC-U)

1. Turn on "Log the game's hits" and start the game. The log should say `game hits are
   logged` (or why not).
2. Put the Test Blaster in hand and stand near an enemy (not an NPC). Shoot it a few times
   with the Blaster (it still fires the Lancer). Expected: `game hit:` lines with
   `(the held weapon)`. These show the Lancer's real mask and damage.
3. Next to a live enemy, use **Kill the nearest creature**. Expected:
   - a `hit probe: ... posted` line;
   - the enemy dies;
   - a `kill: xp[33] +N -> openrac-weapons/test-c` line, with the HUD's XP going up.

   A `death: record item ...` line instead means the credit did not go through the held
   moby. In that case the plan's fallback (our own hit log at the death) is needed.
4. Use **Hit the nearest creature** a few times on a tougher enemy: it should react to each
   hit, with no crash.
5. Send the whole log.

## Results

### Run 1: NTSC-U, 0.6.0 (17 Dec 2026)

- **Pass: a hit posted as the held weapon credits the Blaster.** For example,
  `hit probe: 1000 damage to slot 388 (class 2638) from the held moby (slot 1150, hand 33, mask
  0x10001): posted` was followed by `kill: xp[33] +48 -> openrac-weapons/test-c`. The same
  happened for 414 (2638), 292 and 293 (2501). The game takes `moby_hit`'s attacker as the
  hit's source, and the held moby maps to the item in hand. The plan's main risk is cleared,
  so no fallback is needed.
- Some posted hits were followed by no kill line (slots 1159, 1163, 1166: spawned mobys of
  class 2638, possibly already dying, or not counted as kills). These are not a problem for
  the Blaster: shots will only post to what they actually hit.
- **The hit logger saw nothing**: `game hits are logged`, but no `game hit:` line, with the
  Lancer firing too. Either the Lancer's rounds don't go through the posted-hit path the
  callback watches, or they carry no attacker (the logger skipped attacker -1). The Lancer's
  own mask is therefore unknown. 0x10001 (RACRL's non-contact mask) works, so the Blaster
  uses it.
- Other `death:` lines show `record item 255, hit by class 2906 / 3303`: kills by
  something else (not the hero's weapons), which give no XP.
