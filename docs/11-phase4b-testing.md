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
