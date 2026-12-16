# Phase 4b testing (openrac-weapons 0.5.0)

What 0.5.0 adds over 0.4.2 (plan: [10-phase4b-plan.md](10-phase4b-plan.md)):

- A third test weapon, **Test Blaster** (`openrac-weapons/test-c`): the Lancer's hand pose and
  fire, with the RaC1 Blaster's model in Ratchet's hand in place of the Lancer.
- At load the mod copies `moby_168.glb` and the pictures it names from your prepared RaC1 data
  (`port/<version>/level_00/mobys/`) into its own folder under `rac1/`. It is never in the zip.
- Settings, section "Test Blaster model (tuning)": scale, offset x/y/z, rotation x/y/z. They
  apply while the game runs (change them in the launcher), so the grip can be lined up live.
- Menu: "Test Blaster" to put it in hand, its ammo, and "Blaster model: copied / missing".

Host tests: 264 registry checks and 170 backend checks pass (gcc and clang).

## Steps (NTSC-U first)

Check the log first for `[orw] Blaster model: rac1/mobys/moby_168.glb from ...`. If it says
`none:`, send me that line: it says why (RaC1 not prepared, folder not found, copy refused).

1. Put the Test Blaster in hand from the menu. Expected: the RaC1 Blaster in his hand, no Lancer
   showing; log `model rac1/mobys/moby_168.glb in the hand of openrac-weapons/test-c`.
2. Walk, jump, strafe, fire. Take a screenshot or two. If the model sits wrong (size, angle,
   position), change the tuning settings until it looks right and tell me the values.
3. Switch to the Test Rifle, Test Lobber, the wrench and a stock weapon: the model goes and each
   weapon's own look comes back; switch back to the Blaster: it returns.
4. Level reload or death, save and load, flight: the Blaster comes back with its model.
5. A cutscene and swimming with it held: no Lancer flashing over it.
6. Optional: smoke test on PAL and v2.00 (steps 1, 3, 4).

## Results



### Run 1: NTSC-U, 0.5.0 (16 Dec 2026)

- **Fail: the model's attach was refused**, logged every tick (`model: attach to the hand refused
  (held class 1490)`), so the Lancer stayed. 0.5.0 found the hero as the moby of class 0 and
  attached at the hand's attach point (`OPENRAC_ATTACH_HELD`).
- **0.5.1:** finds the hero with `figure_slot(-1)` (the SDK's own answer), tries the attach point,
  then the hero's grip joint 56 without the flag (what RACRL's mod uses). A refusal is retried
  once a second and logged once a load, and the first refusal logs the hero slot and every held
  piece, so the next log shows exactly what was refused.

### Run 2: NTSC-U, 0.5.1 (16 Dec 2026)

- **Pass: the model is copied and attached.** `Blaster model: ... from ...\rac1\data\port\ntsc\
  level_00\mobys\moby_168.glb (117516 bytes, 2 pictures)`. The hero's slot is 0; `hero_held`
  lists the hand piece (item 33, class 1490) at attach point 0, which `prop_attach` with
  `OPENRAC_ATTACH_HELD` **refuses**; the grip joint 56 without the flag is **taken**. Screenshot:
  the Blaster sits in the hand at a sensible size with scale 7/48 and no offset.
- **Fail: the Lancer is still drawn** with the Blaster. `moby_hide` on the held moby's slot was
  not enough (or was refused: 0.5.1 did not log it).
- **0.5.2:** also hides the held moby with a render-only replacement of no class
  (`moby_visuals`, class -1), as RACRL's mod does, and logs both results once.
- **0.5.3:** the Test Blaster had no levels (shown as max level). It now has three (3,000 and
  9,000 XP; ammo cap 200, 250, 300) and its own "XP to the next level" and level rows.

### Run 3: NTSC-U, 0.5.3 (16 Dec 2026)

- **Pass: both hides are taken.** `hide held moby 0x01C85FC0: slot 1171 (moby_hide ok),
  moby_visuals ok`. Levels given from the menu work (level 2 at 250 ammo, level 3 at 300).
- **Fail: Test Blaster kills give no XP.** Enemies die (bolts rise 840 → 1102) but no
  `[orw] kill:` line appears, so the kill raised none of the watched items (33, 30, 42). With the
  Test Rifle (the same Lancer look, no model) kills log `kill: xp[33] +48`.
- **How the game picks the item** (decomp, `SetDeathBits` / func_002A6C58): the dying moby's
  damage record (pvars[0]) byte +0x17 is the item credited; 255 credits nothing. The hit sets it
  (`moby_update_aim_target_strength`, func in 002A7750.c) from `moby_get_kind_slot(attacker)`:
  a few shot classes by name, then **the hero's held moby (hero +0x1220) → the item in hand
  (+0x1248)**, then a class match against each item's row. So a hit whose attacker is no longer
  recognised as the held moby, or a hit by something else, credits another item or none.
  `moby_hide` sets flag 0x1 at moby +0x34, a flag the game itself reads; `moby_visuals` is
  render-only. Not yet known which (if either) changes the hit.
- **0.5.4 (diagnostics):** each Moby_RecordDeath with a custom weapon bound and in hand (or its
  shots flying) that raised no watched item, or raised any other item, logs `death: record item
  N, hit by class C, hand H, ... other gains: ...`. A new setting, **Hide the held Lancer by**
  (both / moby_visuals only / moby_hide only / not hidden), finds which hide stops the credit.

### Run 4: NTSC-U, 0.5.4 (16 Dec 2026)

- **Pass: Test Blaster kills credit the Blaster** with hide mode moby_visuals only (+48, +48,
  +143; again later +14, +14, +42, +143, +71), moby_hide only (+24, +24, +71) and not hidden
  (+19, +57, +19): every gain landed on xp[33] and went to test-c (737 XP at the end). So neither
  hide stops the credit.
- With both hides (the 0.5.3 setting) this run logged only `death:` lines and no kill. Every
  `death:` line in every mode reads `record item 0 (or 255), hit by class -1, 0 shots, no gains`,
  in a batch of about 12 at each area, so those are breakables (crates and the like) that give no
  XP, not enemies. Most likely no enemy died with both hides on in this run, and 0.5.3's "no XP"
  was the same; to be confirmed with enemies on "both".
- Only **both** hides the Lancer (user, 16 Dec 2026): moby_visuals alone or moby_hide alone
  leaves it drawn. "both" stays the default, and **enemy kills on "both" credit the Blaster**
  (user: the XP goes up with about 3 kills). Blaster kill XP: PASS.

### Run 5: NTSC-U, 0.5.4 (16 Dec 2026)

- **Pass (steps 3, 4, 5 in part):** the Blaster model comes back correctly after switching
  weapons, after a death, and after save and load. Swimming puts it away, and it comes back as
  the Blaster with no Lancer. Cutscenes put guns away (user), so the cutscene check is only
  that it comes back after one. Flight to a new planet: the Blaster is back at once on
  arrival (landing cutscene included). **Phase 4b PASSES on NTSC-U** (PAL and v2.00 optional).
