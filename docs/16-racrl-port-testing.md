# 16. RACRL Blaster on the framework: test steps

Build: `racrl-blaster` 0.1.2 with `openrac-weapons` 0.8.0 (unchanged). Plan in
[15-racrl-port-plan.md](15-racrl-port-plan.md); every change to RACRL's code is
in CHANGES.md, now in [glawks/blaster-example](https://github.com/glawks/blaster-example/blob/main/CHANGES.md).

## Setup (NTSC-U, Windows)

1. Pull, run `build.cmd`. `dist\` now has `racrl-blaster-0.1.2-windows-x86_64.zip`
   (our own `rac1-blaster` is no longer packaged).
2. In the launcher: add the racrl-blaster zip. Enable `openrac-weapons` and
   `racrl-blaster`. **Disable** `rac1-blaster` (ours) and RACRL's original
   `racrl-blaster-dev` (it binds item 15 and has its own quick select). EQS may
   stay off for this test.
3. RaC1 US must be prepared in the same OpenRAC install (as for RACRL's mod).
4. Load a save on **Oozla** or **Barlow** (the port is still limited to those).

## Test

1. OpenRAC menu, openrac-weapons tab: "Another mod's weapon" row, **Put in hand**.
2. Expect: the RaC1 Blaster model in hand with the opening animation, no
   Gravity Bomb visible.
3. Hold Circle: bolts from the barrel, firing animation, sounds, reticle on a
   target, sparks on impact.
4. Ammo on the framework HUD goes down one per shot.
5. Kill a few enemies: the Blaster's XP on the framework HUD goes up; Gravity
   Bomb and Lancer XP do not.
6. Switch away and back, die, save and reload: the Blaster comes back and keeps
   its ammo and XP.

## Log lines to look for

- `racrl-blaster: registered key=rac1.blaster id=racrl-blaster/blaster handle=… slot=33 look=42`
- `racrl-blaster: Prepared RAC1 assets…`
- `racrl-blaster: Blaster selected=1, ammo=…, XP=…, level=…`
- `racrl-blaster: First Blaster shot. Item 33, ammo …`
- `openrac-weapons: death: …` lines after kills, with the XP moved to the Blaster.
- A `refused level=… prop=… live=0` line means registration failed; the line
  just before it from openrac-weapons says why.

## Results

(none yet)

- 0.1.0, NTSC-U: not loaded, "Cannot create or verify model cache". 0.1.1 takes
  its folder from the port's `plugins_folder` instead of the DLL's path, makes
  `local/` if needed and logs the Windows error for a cache file.
- 0.1.1, NTSC-U (Oozla): loads, registers (handle 3, id 33, look 42), in hand
  with class 3299, fires ("First Blaster shot. Item 33"), hits land, but the
  bolts and sparks are invisible. Cause: the SDK packager only takes the
  manifest, library and README/LICENSE files, so `local/falloff.glb` was not in
  the archive and every billboard prop failed. 0.1.2 writes it out at load.
  The 7 `death:` lines in that run all say record item 0 with no XP: to check
  whether they were crates or enemies.
- 0.1.2, NTSC-U (Oozla), 17 Dec 2026: **PASS.** Bolts and sparks visible, and
  enemy kills give the Blaster its own XP through the framework. The earlier
  no-XP deaths were crates (crates never give XP).
- 0.1.3: the level 1/4 limit removed; to test on another planet.
